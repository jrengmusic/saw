#pragma once
#include <jam.h>
#include "generated/Generated.h"
#include "Stdio.h"

/** @brief MCP server on standard input and output, with one tool that runs saw command lines.
 *
 *  A command can take minutes, and the client must still get an answer to each other message. So the
 *  message thread only reads and answers messages, and each command runs on one worker thread.
 *
 *  One worker is sufficient, and more than one is not correct. A command sets the working folder, and the
 *  process has one working folder. Calls thus run one at a time, in the order of their arrival, and the
 *  replies keep that order.
 *
 *  A cancelled call ends without a reply. A waiting call never starts. A running call stops at the next
 *  point where the command reads the exit signal of its job.
 *
 *  When the input closes, the process ends and does not wait for a running call.
 *
 *  @see Run, Stdio::getReplyOutput
 */
class ToolServer : public jam::ApplicationBase, private jam::AsyncUpdater
{
public:
    /** @brief Creates the server, registers the tool `run`, and quits when the input closes. */
    ToolServer();

    /** @brief Returns the application name, which is the project name.
     *
     *  @return The project name.
     */
    const jam::String getApplicationName() override;

    /** @brief Returns the application version.
     *
     *  @return The version string of the project.
     */
    const jam::String getApplicationVersion() override;

    /** @brief Allows more than one instance of the application.
     *
     *  @return True.
     */
    bool moreThanOneInstanceAllowed() override;

    /** @brief Starts the server on standard input and output. */
    void initialise (const jam::String&) override;

    /** @brief Does nothing. */
    void shutdown() override;

    /** @brief Does nothing. */
    void anotherInstanceStarted (const jam::String&) override;

    /** @brief Quits the application when the system asks for it. */
    void systemRequestedQuit() override;

    /** @brief Does nothing when the application is suspended. */
    void suspended() override;

    /** @brief Does nothing when the application is resumed. */
    void resumed() override;

    /** @brief Does nothing on an unhandled exception. */
    void unhandledException (const std::exception*, const jam::String&, int) override;

private:
    /** @brief One `run` call, from its arrival to its reply.
     *
     *  The request document lives only for the call of the tool function, and the command runs later on
     *  the worker thread. The call thus takes its own copy of the folder, the arguments and the standard
     *  input.
     *
     *  The worker thread writes output and status, and then sets isFinished. The message thread reads them
     *  only after it reads isFinished as true. No lock is necessary.
     */
    struct Run : jam::ThreadPoolJob
    {
        /** @brief Copies what the command needs out of the request.
         *
         *  @param requestId        The id of the request. It is the name of the job, so that a cancel finds the call.
         *  @param document         The parsed request. It must have passed the input schema of the tool.
         *  @param requestArguments The arguments object of the request.
         *  @param newOwner         The updater that sends the reply. It must outlive this object.
         */
        Run (const jam::String& requestId, const jam::JsonDocument& document, const jam::Document::Element& requestArguments, jam::AsyncUpdater& newOwner);

        /** @brief Runs the command on the worker thread and keeps its result for the message thread.
         *
         *  An exception of the command becomes a failed status, because an exception that leaves the worker
         *  ends the server, and with it all calls of the session.
         *
         *  @return The job status that removes the job from the pool.
         */
        JobStatus runJob() override;

        /** @brief The absolute folder of the command. */
        jam::String directory;
        /** @brief The command line, without the program name. */
        jam::Strings arguments;
        /** @brief The standard input of the command. Empty text is input. No value means the null device. */
        std::optional<jam::String> standardInput;
        /** @brief The updater that the worker triggers when the result is complete. */
        jam::AsyncUpdater& owner;
        /** @brief Publishes output and status to the message thread. The worker sets it last. */
        std::atomic<bool> isFinished { false };
        /** @brief The result of the command, already within the reply limit. */
        Stdio::Output output;
        /** @brief Fails only when the command could not run. A command that runs and fails reports it in output. */
        jam::Result status { jam::Result::ok() };
    };

    /** @brief Gives the pool options: one thread, with a stack for deep recursion.
     *
     *  A filter of `saw json` can call itself to a large depth. The build gives the main thread a stack for
     *  that, and a worker thread does not get it from the build. The size is equal to mainThreadStackSize
     *  in project-info.md, so a filter has the same depth in both modes.
     *
     *  @return The options of the one worker.
     */
    static jam::ThreadPool::Options getPoolOptions();

    /** @brief Queues one `run` request behind the calls that came before it.
     *
     *  The function returns at once, so the server reads the next message while the command waits or runs.
     *
     *  @param requestId The id of the request to answer.
     *  @param document  The parsed request. The function copies what the command needs from it.
     *  @param arguments The arguments object of the request.
     */
    void runTool (const jam::String& requestId, const jam::JsonDocument& document, const jam::Document::Element& arguments);

    /** @brief Sends the replies of the finished calls in order, then starts the next call.
     *
     *  It runs on the message thread, which is the only thread that changes the list of calls. The next
     *  call starts only here, after the call before it left the list.
     */
    void handleAsyncUpdate() override;

    /** @brief Sends the result of a finished call.
     *
     *  JSON text holds only valid UTF-8. An output or an error text that is not valid goes out as base64
     *  under its own member name, so the client can restore each byte. The two texts are independent.
     *
     *  The bytes go from the output documents to the stream and are not joined into one text.
     *
     *  @param run A finished call that is not cancelled.
     */
    void sendReply (const Run& run);

    /** @brief The MCP server on standard input and output, with the tool table built from the server tool definitions. */
    jam::ModelContextServer server { BinaryData::getString (jam::String { files::serverTools }), ProjectInfo::projectName, ProjectInfo::versionString };

    /** @brief The calls that have no reply yet, in arrival order. The first one is running, or is the next to run. */
    jam::Owner<Run> runs;

    /** @brief The one worker thread.
     *
     *  It is declared after runs, so it is destroyed first. The worker then stops before the call that it
     *  runs is destroyed.
     */
    jam::ThreadPool pool { getPoolOptions() };

    JAM_DECLARE_NON_COPYABLE (ToolServer)
};
