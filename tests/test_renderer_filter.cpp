#include <gtest/gtest.h>
#include "ui/renderer.hpp"
#include <fcntl.h>
#include <unistd.h>
#include <string>

// forward_output() is the filter every child byte passes through, and it is
// stateful across calls (pending CSI, string body). The e2e suites cover it
// end to end but never split a sequence at a chosen point; here stdout is a
// pipe, so the forwarded bytes are read back exactly and chunks are ours to
// choose. tty_fd_ stays -1 (no init): the ioctl-derived bar tracking is
// skipped, the filtering itself is not.

namespace {

class ForwardOutputTest : public ::testing::Test {
   protected:
    void SetUp() override {
        fflush(stdout);
        saved_stdout_ = dup(STDOUT_FILENO);
        int fds[2];
        ASSERT_EQ(pipe(fds), 0);
        read_fd_ = fds[0];
        write_fd_ = fds[1];
        fcntl(read_fd_, F_SETFL, fcntl(read_fd_, F_GETFL) | O_NONBLOCK);
        dup2(write_fd_, STDOUT_FILENO);
    }

    void TearDown() override {
        fflush(stdout);
        dup2(saved_stdout_, STDOUT_FILENO);
        close(saved_stdout_);
        close(read_fd_);
        close(write_fd_);
    }

    // Feed one chunk and return everything forwarded so far.
    std::string Feed(const std::string& data) {
        renderer_.forward_output(data.data(), data.size());
        fflush(stdout);
        std::string out;
        char buf[4096];
        for (;;) {
            const ssize_t n = read(read_fd_, buf, sizeof(buf));
            if (n <= 0)
                break;
            out.append(buf, static_cast<size_t>(n));
        }
        return out;
    }

    Renderer renderer_;
    int saved_stdout_ = -1;
    int read_fd_ = -1;
    int write_fd_ = -1;
};

}  // namespace

TEST_F(ForwardOutputTest, DropsAltScreenTogglesAndKeepsTheRest) {
    EXPECT_EQ(Feed("\x1b[?1049h" "X" "\x1b[?1049l" "Y"), "XY");
}

TEST_F(ForwardOutputTest, FiltersACsiSplitAcrossChunks) {
    EXPECT_EQ(Feed("\x1b[?10"), "");
    EXPECT_EQ(Feed("49l" "Z"), "Z");
}

TEST_F(ForwardOutputTest, ForwardsStringBodiesVerbatim) {
    // An OSC title is the child's to draw (the outer terminal owns the title);
    // it is passed through, including its terminator.
    EXPECT_EQ(Feed("\x1b]0;title\x07" "Z"), "\x1b]0;title\x07" "Z");
}

TEST_F(ForwardOutputTest, EscInsideAStringEndsItAndStillFilters) {
    // The outer terminal ends the OSC at ESC and executes what follows, so the
    // filter closes the string with ST and still drops the ?1049l.
    const std::string out = Feed("\x1b]0;u\x1b[?1049l" "Z");
    EXPECT_EQ(out.find("\x1b[?1049l"), std::string::npos) << "the alt-screen exit leaked";
    EXPECT_NE(out.find("\x1b\\"), std::string::npos) << "the outer string was left open";
    EXPECT_EQ(out.back(), 'Z');
}

TEST_F(ForwardOutputTest, FiltersRawC1Csi) {
    EXPECT_EQ(Feed("\x9b?1049l" "Z"), "Z");
}

TEST_F(ForwardOutputTest, FiltersUtf8C1CsiSplitAfterTheLeadByte) {
    EXPECT_EQ(Feed("\xc2"), "");
    EXPECT_EQ(Feed("\x9b?1049l" "Z"), "Z");
}

TEST_F(ForwardOutputTest, TracksAUtf8C1StringIntroducer) {
    // C2 9D is OSC in UTF-8: the ?1049l after its ESC must not leak, and the
    // outer string must be closed with ST.
    const std::string out = Feed("\xc2\x9d" "\x1b[?1049l" "Z");
    EXPECT_EQ(out.find("?1049l"), std::string::npos);
    EXPECT_NE(out.find("\xc2\x9d\x1b\\"), std::string::npos);
}

TEST_F(ForwardOutputTest, C2AtChunkEndWaitsForTheNextByte) {
    EXPECT_EQ(Feed("\xc2"), "");
    EXPECT_EQ(Feed("A"), "\xc2" "A");  // an ordinary C2 xx character after all
}
