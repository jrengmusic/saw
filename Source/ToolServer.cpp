#include "ToolServer.h"
#include "CommandLine.h"

ToolServer::ToolServer()
{
    server.addTool (Id::run, [this] (const jam::Identifier&, const jam::String& requestId, const jam::JsonDocument& document, const jam::Document::Element& arguments)
    {
        runTool (requestId, document, arguments);
    });

    server.onCancelled = [this] (const jam::String& requestId)
    {
        for (int index { runs.size() - 1 }; index >= 0; --index)
        {
            auto& run { runs.at (static_cast<size_t> (index)) };

            if (run->getJobName().compare (requestId) == 0 and pool.removeJob (run.get(), true, jam::ThreadPoolJobs<Run>::noWait))
                runs.remove (index);
        }

        triggerAsyncUpdate();
    };

    server.onInputClosed = [this]
    {
        quit();
    };
}

const jam::String ToolServer::getApplicationName()
{
    return ProjectInfo::projectName;
}

const jam::String ToolServer::getApplicationVersion()
{
    return ProjectInfo::versionString;
}

bool ToolServer::moreThanOneInstanceAllowed()
{
    return true;
}

void ToolServer::initialise (const jam::String&)
{
    server.start();
}

void ToolServer::shutdown()
{
}

void ToolServer::anotherInstanceStarted (const jam::String&)
{
}

void ToolServer::systemRequestedQuit()
{
    quit();
}

void ToolServer::suspended()
{
}

void ToolServer::resumed()
{
}

void ToolServer::unhandledException (const std::exception*, const jam::String&, int)
{
}

template <typename Function>
static bool isValidText (const Function& applyText)
{
    bool isValid { true };
    applyText ([&isValid] (std::string_view text) { isValid = isValid and jam::Codec::Utf8::isValid (text); });
    return isValid;
}

template <typename Function>
static void setText (jam::ModelContextServer::Content& content, std::string_view plainName, std::string_view encodedName, const Function& applyText, bool isValid)
{
    if (isValid)
        content.setText (plainName, applyText);
    else
        content.setBase64 (encodedName, applyText);
}

jam::ThreadPool::Options ToolServer::getPoolOptions()
{
    static constexpr int threadCount { 1 };
    static constexpr size_t workerStackSizeBytes { 0x10000000 };

    return jam::ThreadPool::Options {}.withNumberOfThreads (threadCount)
                                      .withThreadStackSizeBytes (workerStackSizeBytes);
}

ToolServer::Run::Run (const jam::String& requestId, const jam::JsonDocument& document, const jam::Document::Element& requestArguments, jam::AsyncUpdater& newOwner)
    : jam::ThreadPoolJob { requestId }
    , directory { document.getString (document.get (requestArguments, jam::Strings::getView (Id::directory.toString()))) }
    , owner { newOwner }
{
    const auto& argumentTokens { *document.getChildByToken (requestArguments, document.get (requestArguments, mcp::Member::arguments))->get<jam::Document::Tokens> (Id::tokens) };
    arguments.ensureStorageAllocated (argumentTokens.size());

    for (int index { 0 }; index < argumentTokens.size(); ++index)
        arguments.add (document.getString (argumentTokens.at (index)));

    if (document.contains (requestArguments, Id::standardInput))
        standardInput.emplace (document.getString (document.get (requestArguments, Id::standardInput)));
}

jam::ThreadPoolJob::JobStatus ToolServer::Run::runJob()
{
    try
    {
        if (jam::File::isAbsolutePath (directory) and jam::File { directory }.setAsCurrentWorkingDirectory())
        {
            jam::Array<std::string_view> commandArguments;
            commandArguments.ensureStorageAllocated (arguments.size());

            for (int index { 0 }; index < arguments.size(); ++index)
                commandArguments.add (arguments.getView (index));

            const jam::Span<const std::string_view> span { commandArguments.data(), static_cast<size_t> (commandArguments.size()) };
            const Input::Source input { standardInput.has_value() ? Input::Source { jam::Strings::getView (standardInput.value()) } : Input::Source { Input::NullDevice {} } };
            output = Stdio::getReplyOutput (CommandLine::run (span, input));
        }
        else
        {
            status = jam::Result::fail (text::Diagnostics::failDirectory);
        }
    }
    catch (const std::exception& error)
    {
        status = jam::Result::fail (error.what());
    }

    return jam::ThreadPoolJobs<Run>::setFinished (*this, owner);
}

void ToolServer::runTool (const jam::String& requestId, const jam::JsonDocument& document, const jam::Document::Element& arguments)
{
    runs.add (std::make_unique<Run> (requestId, document, arguments, static_cast<jam::AsyncUpdater&> (*this)));
    triggerAsyncUpdate();
}

void ToolServer::handleAsyncUpdate()
{
    while (not runs.isEmpty() and runs.at (0)->isFinished.load (std::memory_order_acquire))
    {
        if (not runs.at (0)->shouldExit())
            sendReply (*runs.at (0));

        pool.removeJob (runs.at (0).get(), false, jam::ThreadPoolJobs<Run>::waitForJob);
        runs.remove (0);
    }

    if (not runs.isEmpty() and not pool.contains (runs.at (0).get()) and not runs.at (0)->isFinished.load (std::memory_order_acquire))
        pool.addJob (runs.at (0).get(), false);
}

void ToolServer::sendReply (const Run& run)
{
    if (run.status.wasOk())
    {
        const auto& [exitCode, documents, failures, errorDocuments] { run.output };
        static constexpr std::array<std::string_view, 3> statusValues { Id::okValue, Id::mismatchValue, Id::errorValue };
        const auto statusText { statusValues.at (static_cast<size_t> (jam::clip (exitCode, Stdio::exitSuccess, Stdio::exitError))) };
        const auto applyOutput { [&documents = documents] (const auto& appendText)
        {
            for (const auto& outputDocument : documents)
                appendText (outputDocument->getBytes());
        } };
        const auto applyErrors { [&failures = failures, &errorDocuments = errorDocuments] (const auto& appendText)
        {
            for (const auto& errorDocument : errorDocuments)
                appendText (errorDocument->getBytes());

            for (const auto& failure : failures)
                Stdio::applyToPieces (failure, appendText);
        } };
        const bool isOutputValid { isValidText (applyOutput) };
        const bool areErrorsValid { isValidText (applyErrors) };

        server.sendResponse (run.getJobName(), [statusText, &applyOutput, &applyErrors, isOutputValid, areErrorsValid] (jam::ModelContextServer::Content& content)
        {
            content.setText (Id::commandStatus, [statusText] (const auto& appendText) { appendText (statusText); });
            setText (content, Id::output, Id::outputBase64, applyOutput, isOutputValid);
            setText (content, Id::errors, Id::errorsBase64, applyErrors, areErrorsValid);
        });
    }
    else
        server.sendToolError (run.getJobName(), run.status.getErrorMessage());
}
