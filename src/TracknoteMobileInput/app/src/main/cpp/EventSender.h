#ifndef MOBILEINPUT_EVENTSENDER_H
#define MOBILEINPUT_EVENTSENDER_H

#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>

#include <game-activity/GameActivity.h>

/*!
 * Streams motion events to a desktop app over TCP, one JSON object per line.
 *
 * Networking runs on its own thread so that a slow or missing server never
 * stalls rendering. Events that happen while there is no connection are
 * dropped.
 */
class EventSender {
public:
    /*! The process-wide sender. It is intentionally never destroyed. */
    static EventSender& instance();

    /*! Sets the server to connect to. Used on the next connection attempt. */
    void setServer(const std::string& host, int port, const std::string& code);

    /*! Starts the network thread. Safe to call more than once. */
    void start();

    /*!
     * Queues a motion event. Does not block on the network.
     *
     * @param event the event to send
     * @param width width of the surface the coordinates are relative to, in
     * pixels
     * @param height height of that surface, in pixels
     */
    void send(const GameActivityMotionEvent& event, int width, int height);

private:
    struct Message {
        std::string line;
        bool isMove;
    };

    EventSender() = default;

    void run();

    std::mutex mutex_;
    std::condition_variable pending_;
    std::deque<Message> queue_;
    std::string host_; // empty until the user enters one
    std::string code_;
    int port_ = 5555;
    bool started_ = false;
    bool connected_ = false;
};

#endif // MOBILEINPUT_EVENTSENDER_H
