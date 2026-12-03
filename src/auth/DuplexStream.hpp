#pragma once

#include <memory>
#include <string>
#include <vector>

class Session;

// A single authenticated newline-delimited, full-duplex HTTPS request.
// Methods may be called from the UI thread. Destruction cancels and joins
// the worker before returning.
class CollaborationStream {
public:
    virtual ~CollaborationStream() = default;
    virtual bool Send(const std::string& line) = 0;
    virtual std::vector<std::string> TakeLines() = 0;
    virtual bool Connected() const = 0;
    virtual bool Finished() const = 0;
    virtual std::string Error() const = 0;
    virtual void Cancel() = 0;
};

class DuplexStream : public CollaborationStream {
public:
    DuplexStream(const std::string& url, Session& session,
                 const std::string& firstLine);
    ~DuplexStream();
    DuplexStream(const DuplexStream&) = delete;
    DuplexStream& operator=(const DuplexStream&) = delete;

    bool Send(const std::string& line) override;
    std::vector<std::string> TakeLines() override;
    bool Connected() const override;
    bool Finished() const override;
    std::string Error() const override;
    void Cancel() override;

private:
    struct State;
    std::unique_ptr<State> state;
};
