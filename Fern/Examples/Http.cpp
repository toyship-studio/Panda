// A request over HTTP on the network stack of the system (NSURLSession, WinHTTP, libcurl).
//
//     FernHttpExample [url]
//
// The answer comes back on the thread that asked: the client hands it to a PandaAsync scheduler,
// and it is the loop of the program that runs the completions — once a frame in an application
// with a window, in a plain loop here. No thread of the stack ever calls the code of the program.

#include <Fern/Net/Http.hpp>

#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

int main(int argc, char **argv) {
    PandaAsync::SchedulerDesc schedulerDesc;
    schedulerDesc.workerCount = 1;
    schedulerDesc.name = "example";
    PandaAsync::Scheduler scheduler(schedulerDesc);
    scheduler.registerMainThread();

    Fern::Net::Client client(scheduler);
    Fern::Net::Request request;
    request.url = argc > 1 ? argv[1] : "https://example.com/";
    request.timeouts.totalSeconds = 30;

    bool done = false;
    int result = 1;
    client.send(
        request,
        [&](Fern::Net::Response &&response) {
            done = true;
            if (response.error != Fern::Net::Error::None) {
                std::printf("%s: %s\n", request.url.c_str(), Fern::Net::errorName(response.error));
                return;
            }
            std::printf("%d from %s\n", response.status, response.finalUrl.c_str());
            if (const Fern::Net::Header *type = response.header("Content-Type")) {
                std::printf("Content-Type: %s\n", type->value.c_str());
            }
            std::printf("%zu bytes\n", response.body.size());
            result = response.ok() ? 0 : 1;
        },
        [](const Fern::Net::Progress &progress) {
            std::printf("received %llu bytes\n", static_cast<unsigned long long>(progress.received));
        }
    );

    while (!done) {
        scheduler.processCompletions();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return result;
}
