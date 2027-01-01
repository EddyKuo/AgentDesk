#pragma once
// How many frames the window still owes and how long its main loop may sleep: one rule for both
// systems' loops. Nothing here reads a clock or draws.

namespace agentdesk::ui {

class FramePacer {
public:
    // A window message: input or a change of size. Three frames, as the interface needs a second
    // one to settle what the first laid out, and a key's release may come with the third.
    void input();
    // Another thread has news (output, an answer, a finished read).
    void woken();
    // The wait ran out. Says nothing while frames are owed: the wait was zero then, and a frame
    // must never pay for itself with another.
    void timed_out();
    // Nobody can see the window: nothing is owed.
    void hidden();

    [[nodiscard]] bool due() const { return owed_ > 0; }
    // A frame was drawn. `more_input`: some input is still queued, so the next one cannot wait.
    void drew(bool more_input);

    // Milliseconds to sleep at most, `next_ms` being when the interface wants its next frame: 0
    // while frames are owed. After news or a timer drew one frame, a second follows shortly to
    // settle the layout (a menu that opened is measured in one frame and shown in the next),
    // unless the next frame is about to come anyway. Ask right before sleeping: timed_out() goes by
    // the last answer.
    [[nodiscard]] long long wait_ms(long long next_ms);

private:
    void owe(int frames);  // at least this many

    int owed_ = 3;           // a new window
    bool settle_ = false;    // the last frame came from news or a timer
    bool settling_ = false;  // the wait under way ends with the frame that settles it
};

}  // namespace agentdesk::ui
