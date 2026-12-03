#include "auth/DuplexStream.hpp"

#include "auth/Http.hpp"
#include "auth/Session.hpp"
#include "auth/Wipe.hpp"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <curl/curl.h>
#include <deque>
#include <mutex>
#include <thread>

struct DuplexStream::State {
    std::mutex mutex;
    std::deque<std::string> outgoing;
    size_t offset = 0;
    std::vector<std::string> incoming;
    std::string partial;
    size_t incomingBytes = 0;
    std::string error;
    std::atomic<bool> cancel{false};
    std::atomic<bool> finished{false};
    std::atomic<bool> connected{false};
    std::thread worker;

    static size_t Read(char* buffer, size_t size, size_t count, void* user) {
        auto& s = *static_cast<State*>(user);
        std::lock_guard<std::mutex> lock(s.mutex);
        if (s.cancel)
            return CURL_READFUNC_ABORT;
        if (s.outgoing.empty())
            return CURL_READFUNC_PAUSE;
        auto& front = s.outgoing.front();
        size_t bytes = std::min(size * count, front.size() - s.offset);
        std::memcpy(buffer, front.data() + s.offset, bytes);
        s.offset += bytes;
        if (s.offset == front.size()) {
            s.outgoing.pop_front();
            s.offset = 0;
        }
        return bytes;
    }

    static size_t Write(char* buffer, size_t size, size_t count, void* user) {
        auto& s = *static_cast<State*>(user);
        const size_t bytes = size * count;
        std::lock_guard<std::mutex> lock(s.mutex);
        // Bound malformed or malicious stream frames.
        constexpr size_t limit = 16 * 1024 * 1024;
        if (bytes > limit || s.partial.size() + s.incomingBytes > limit - bytes)
            return 0;
        s.partial.append(buffer, bytes);
        size_t newline;
        while ((newline = s.partial.find('\n')) != std::string::npos) {
            s.incoming.push_back(s.partial.substr(0, newline));
            s.incomingBytes += newline;
            s.partial.erase(0, newline + 1);
        }
        return bytes;
    }

    static size_t Header(char* buffer, size_t size, size_t count, void* user) {
        auto& s = *static_cast<State*>(user);
        size_t bytes = size * count;
        std::string line(buffer, bytes);
        if (line.rfind("HTTP/", 0) == 0) {
            auto space = line.find(' ');
            s.connected = space != std::string::npos &&
                          line.compare(space + 1, 3, "200") == 0;
        }
        return bytes;
    }

    void Run(std::string url, Session& session) {
        CURL* easy = nullptr;
        CURLM* multi = nullptr;
        curl_slist* headers = nullptr;
        std::string cookie;
        std::string failure;
        long status = 0;
        if (!CurlReady() || !(easy = curl_easy_init()) ||
            !(multi = curl_multi_init())) {
            failure = "Could not initialize networking";
        } else if (url.rfind("https://", 0) != 0 ||
                   !session.AuthHeader(cookie)) {
            failure = "Sign in to collaborate over a secure connection";
        } else {
            headers = curl_slist_append(headers, cookie.c_str());
            Wipe(cookie);
            headers = curl_slist_append(headers,
                                        "Content-Type: application/x-ndjson");
            headers = curl_slist_append(headers, "Expect:");
            curl_easy_setopt(easy, CURLOPT_URL, url.c_str());
            curl_easy_setopt(easy, CURLOPT_HTTPHEADER, headers);
            curl_easy_setopt(easy, CURLOPT_POST, 1L);
            curl_easy_setopt(easy, CURLOPT_POSTFIELDSIZE_LARGE,
                             static_cast<curl_off_t>(-1));
            curl_easy_setopt(easy, CURLOPT_READFUNCTION, Read);
            curl_easy_setopt(easy, CURLOPT_READDATA, this);
            curl_easy_setopt(easy, CURLOPT_WRITEFUNCTION, Write);
            curl_easy_setopt(easy, CURLOPT_WRITEDATA, this);
            curl_easy_setopt(easy, CURLOPT_HEADERFUNCTION, Header);
            curl_easy_setopt(easy, CURLOPT_HEADERDATA, this);
            curl_easy_setopt(easy, CURLOPT_HTTP_VERSION,
                             static_cast<long>(CURL_HTTP_VERSION_1_1));
            curl_easy_setopt(easy, CURLOPT_SSL_VERIFYPEER, 1L);
            curl_easy_setopt(easy, CURLOPT_SSL_VERIFYHOST, 2L);
            curl_easy_setopt(easy, CURLOPT_CONNECTTIMEOUT, 7L);
            curl_easy_setopt(easy, CURLOPT_NOSIGNAL, 1L);
            curl_easy_setopt(easy, CURLOPT_FOLLOWLOCATION, 0L);
            curl_multi_add_handle(multi, easy);
            int running = 1;
            while (running && !cancel) {
                bool hasData;
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    hasData = !outgoing.empty();
                }
                if (hasData)
                    curl_easy_pause(easy, CURLPAUSE_CONT);
                CURLMcode result = curl_multi_perform(multi, &running);
                if (result != CURLM_OK) {
                    failure = "Collaboration connection failed";
                    break;
                }
                if (running)
                    curl_multi_poll(multi, nullptr, 0, 100, nullptr);
            }
            int remaining = 0;
            while (CURLMsg* msg = curl_multi_info_read(multi, &remaining)) {
                if (msg->msg == CURLMSG_DONE && msg->data.result != CURLE_OK &&
                    !cancel)
                    failure = "Collaboration connection failed";
            }
            curl_easy_getinfo(easy, CURLINFO_RESPONSE_CODE, &status);
            curl_multi_remove_handle(multi, easy);
            if (status == 401)
                session.Expire();
            if (!cancel && status != 200 && failure.empty())
                failure = "The server couldn't start collaboration (" +
                          std::to_string(status) + ")";
        }
        for (curl_slist* h = headers; h; h = h->next)
            Wipe(h->data, std::strlen(h->data));
        curl_slist_free_all(headers);
        if (easy)
            curl_easy_cleanup(easy);
        if (multi)
            curl_multi_cleanup(multi);
        Wipe(cookie);
        {
            std::lock_guard<std::mutex> lock(mutex);
            error = std::move(failure);
        }
        connected = false;
        finished = true;
    }
};

DuplexStream::DuplexStream(const std::string& url, Session& session,
                           const std::string& firstLine)
    : state(new State) {
    state->outgoing.push_back(firstLine + "\n");
    state->worker =
        std::thread([s = state.get(), url, &session] { s->Run(url, session); });
}
DuplexStream::~DuplexStream() {
    Cancel();
    if (state->worker.joinable())
        state->worker.join();
}
bool DuplexStream::Send(const std::string& line) {
    if (line.find('\n') != std::string::npos)
        return false;
    std::lock_guard<std::mutex> lock(state->mutex);
    if (state->finished || state->cancel)
        return false;
    state->outgoing.push_back(line + "\n");
    return true;
}
std::vector<std::string> DuplexStream::TakeLines() {
    std::lock_guard<std::mutex> lock(state->mutex);
    std::vector<std::string> result;
    result.swap(state->incoming);
    state->incomingBytes = 0;
    return result;
}
bool DuplexStream::Finished() const { return state->finished; }
bool DuplexStream::Connected() const { return state->connected; }
std::string DuplexStream::Error() const {
    std::lock_guard<std::mutex> lock(state->mutex);
    return state->error;
}
void DuplexStream::Cancel() { state->cancel = true; }
