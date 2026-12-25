#pragma once
#include "TextDocument.h"
#include "generated/Generated.h"

/** @brief Process exit codes, and the output of a command as documents and failures.
 *
 *  A verb returns an Output, so that no verb writes to a process stream. write sends the
 *  Output to the process streams, once, at the end of the command.
 */
struct Stdio
{
    /** @brief Exit code when a command succeeds or finds matches. */
    static constexpr int exitSuccess { 0 };

    /** @brief Exit code when find matches nothing or --expect disagrees with actual edits. */
    static constexpr int exitMismatch { 1 };

    /** @brief Exit code when argument parsing, validation, I/O, or a transaction fails. */
    static constexpr int exitError { 2 };

    /** @brief Default maximum stdout byte budget before output limiting truncates and appends a trailer. */
    static constexpr size_t outputLimitBytes { 32 * 1024 };

    /** @brief Largest number of output bytes in one reply of the MCP server.
     *
     *  The limit applies to all commands, also to those that take `--all`. A client reads one reply as one
     *  line, and it can close the connection when the line is too long. The output of a command on a large
     *  tree would do that, and the client would lose each call of the session. The limit is much larger
     *  than outputLimitBytes, because `--all` asks for the full output.
     */
    static constexpr size_t replyLimitBytes { 1024 * 1024 };

    /** @brief Line feed that ends each line of a diagnostic and each summary line. */
    static constexpr std::string_view newline { "\n" };

    /** @brief Ordered documents of the standard output of one command, one for each piece of output. */
    using Documents = jam::Array<std::unique_ptr<TextDocument>>;

    /** @brief Result of a command: exit code, the documents of the standard output, the failures, and the documents of the standard error.
     *
     *  The documents are written as they are. The error documents are written first, then the failures as diagnostic lines on
     *  standard error. No copy is made between the creation of the output and its write.
     */
    using Output = std::tuple<int, Documents, jam::Array<jam::Result>, Documents>;

    /** @brief Builds an Output from the documents and the failures of a command.
     *
     *  All of them are moved into the Output.
     *
     *  @param exitCode  The exit code of the command.
     *  @param documents The documents of the standard output, in write order. It is empty when no output is written.
     *  @param failures  The failures, each written as a diagnostic line on standard error. It is empty when there is none.
     *  @param errorDocuments The documents of the standard error, written before the failures. It is empty when there is none.
     *
     *  @return The exit code, the documents, and the failures.
     */
    static Output getOutput (int exitCode, Documents documents = {}, jam::Array<jam::Result> failures = {}, Documents errorDocuments = {});

    /** @brief Wraps text in one document, or returns no document when the text is empty.
     *
     *  @param text The text, moved into the document.
     *
     *  @return One document holding the text, or no document.
     */
    static Documents getDocuments (jam::String&& text);

    /** @brief Wraps a MemoryBlock in one document, or returns no document when the block is empty.
     *
     *  @param block The memory block, moved into the document.
     *
     *  @return One document holding the block, or no document.
     */
    static Documents getDocuments (jam::MemoryBlock&& block);

    /** @brief Appends documents to a list, moving each of them, so that no document is copied.
     *
     *  @param documents      The list that receives the documents.
     *  @param addedDocuments The documents to append. They are moved out.
     */
    static void addDocuments (Documents& documents, Documents&& addedDocuments);

    /** @brief Builds the output of a command that failed with one status.
     *
     *  @param status The failed status.
     *
     *  @return Exit code exitError, no documents, and the status as the only failure.
     */
    static Output getFailure (const jam::Result& status);

    /** @brief Checks whether standard output is connected to an interactive terminal.
     *
     *  @return True when stdout is a TTY.
     */
    static bool isTerminalOutput() noexcept;

    /** @brief Returns the version line: the program name, the version, and the commit in parentheses, ended by a newline.
     *
     *  @return The version line.
     */
    static jam::String getVersionLine();

    /** @brief Checks whether the input of a command is an interactive terminal.
     *
     *  Supplied input is never a terminal. Only the process standard input can be one.
     *
     *  @param input The standard input, the null device, or a supplied text.
     *
     *  @return True when the input is the standard input and standard input is a terminal.
     */
    static bool isTerminalInput (const Input::Source& input);

    /** @brief Formats a diagnostic line with the program name as its prefix.
     *
     *  @tparam Pieces The types of the pieces.
     *  @param pieces  The pieces of the message, without a newline.
     *
     *  @return The program name, the diagnostic separator, the message, and one newline.
     */
    template <typename... Pieces>
    static jam::String getDiagnostic (const Pieces&... pieces)
    {
        jam::String diagnostic;
        appendPiece (diagnostic, ProjectInfo::projectName);
        appendPiece (diagnostic, Id::diagnosticSeparator);
        (appendPiece (diagnostic, pieces), ...);
        jam::Codec::Utf8::appendEncoded (diagnostic, Chars::newline);
        return diagnostic;
    }

    /** @brief Makes a failed status from message pieces, so that no caller joins the text itself.
     *
     *  Use it where the failure must travel as a jam::Result. getFailure() is the form for a complete output.
     *
     *  @tparam Pieces The types of the pieces.
     *  @param pieces  The pieces of the message, without the program name and without a newline.
     *
     *  @return The failed status.
     */
    template <typename... Pieces>
    static jam::Result fail (const Pieces&... pieces)
    {
        jam::String message;
        (appendPiece (message, pieces), ...);
        return jam::Result::fail (message);
    }

    /** @brief Builds the output of a failed command.
     *
     *  @tparam Pieces The types of the pieces of the diagnostic message.
     *  @param pieces  The pieces of the diagnostic message.
     *
     *  @return Exit code exitError, empty standard output, and the diagnostic on standard error.
     */
    template <typename... Pieces>
    static Output getFailure (const Pieces&... pieces)
    {
        return getFailure (fail (pieces...));
    }

    /** @brief Returns the first failed status in the order given.
     *
     *  The order of the statuses decides which failure is returned, so the same inputs give the same failure.
     *
     *  @param statuses The statuses, one for each job, in job order.
     *
     *  @return The first failed status, or ok when every status succeeded.
     */
    static jam::Result getFirstFailure (const jam::Array<jam::Result>& statuses);

    /** @brief Writes both streams of an Output and returns the exit code.
     *
     *  The documents of the standard output are written first, then the error documents and the failures to standard error.
     *  A failed write of the standard output gives exitError, and that failure is reported on standard error.
     *
     *  @param output The command result to write.
     *
     *  @return The exit code of the command, or exitError when the standard output write fails.
     */
    static int write (const Output& output);

    /** @brief Truncates output documents to a byte budget on a line boundary and appends a limit trailer.
     *
     *  Empty owner documents (such as zero-byte backing inputs held for views) are preserved.
     *
     *  @param output         The command output to bound.
     *  @param remainingBytes Maximum bytes still allowed.
     *  @param printedLines   Lines already printed prior to this call.
     *
     *  @return Tuple of the bounded output, remaining bytes, updated printed line count, and omitted line count.
     */
    static std::tuple<Output, size_t, int, int> getLimitedOutput (Output output, size_t remainingBytes, int printedLines);

    /** @brief Limits both streams of a command to the bytes of one MCP reply.
     *
     *  The errors take their bytes first and the output takes the remaining bytes, because a caller that
     *  loses the errors cannot tell why the output is wrong. Each stream is cut at the end of a line, and
     *  each cut stream ends with a line that gives the printed and the omitted lines. Those last lines come
     *  on top of the limit.
     *
     *  The command line has no such limit. Use getLimitedOutput() for the default budget of a verb.
     *
     *  @param output The complete output of a command. It is moved into the result.
     *
     *  @return The output with the same exit code.
     *  @see replyLimitBytes
     */
    static Output getReplyOutput (Output output);

    /** @brief Passes the pieces of the diagnostic line of a failure to a function, in order, without building the line.
     *
     *  The pieces are the program name, the diagnostic separator, the message, and the line feed. The
     *  function writes each piece where it goes, so the line text is never built.
     *
     *  @tparam Function The type of the callable. It takes a std::string_view.
     *  @param failure   The failure whose message is the diagnostic.
     *  @param function  Receives each piece in order.
     */
    template <typename Function>
    static void applyToPieces (const jam::Result& failure, const Function& function)
    {
        const auto& message { failure.getErrorMessage() };
        function (std::string_view { ProjectInfo::projectName });
        function (std::string_view { Id::diagnosticSeparator });
        function (jam::Strings::getView (message));
        function (newline);
    }

private:
    /** @brief Appends one piece to a summary line of the standard output, as UTF-8 bytes.
     *
     *  @param message The line that receives the piece.
     *  @param piece   The piece to append.
     */
    static void appendPiece (jam::String& message, std::string_view piece);

    static void appendPiece (jam::String& message, int piece);

    static void appendPiece (jam::String& message, char32_t piece);

    static void appendPiece (jam::String& message, const jam::Result& piece);
};
