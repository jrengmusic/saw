#include "Stdio.h"
#include "StandardStream.h"
#include "PageRanges.h"

bool Stdio::isTerminalInput (const Input::Source& input)
{
    return std::holds_alternative<Input::StandardInput> (input) and StandardStream::isTerminal (StandardStream::input);
}

bool Stdio::isTerminalOutput() noexcept
{
    return StandardStream::isTerminal (StandardStream::output);
}

jam::String Stdio::getVersionLine()
{
    jam::String line;
    jam::String::appendBytes (line, ProjectInfo::projectName);
    jam::Codec::Utf8::appendEncoded (line, Chars::space);
    jam::String::appendBytes (line, ProjectInfo::versionString);
    jam::Codec::Utf8::appendEncoded (line, Chars::space);
    jam::Codec::Utf8::appendEncoded (line, Chars::openParen);
    jam::String::appendBytes (line, CAST_COMMIT);
    jam::Codec::Utf8::appendEncoded (line, Chars::closeParen);
    jam::Codec::Utf8::appendEncoded (line, Chars::newline);
    return line;
}

static size_t getKeptLength (std::string_view bytes, size_t remainingBytes)
{
    size_t keptLength { 0 };
    size_t newlineIndex { jam::simd::findByte (bytes.data(), bytes.size(), 0, static_cast<char> (Chars::newline)) };

    while (newlineIndex < remainingBytes)
    {
        keptLength = newlineIndex + 1;
        newlineIndex = jam::simd::findByte (bytes.data(), bytes.size(), keptLength, static_cast<char> (Chars::newline));
    }

    return keptLength;
}

static std::tuple<Stdio::Documents, size_t, int, int> getLimitedDocuments (Stdio::Documents documents, size_t remainingBytesBefore, int printedLinesBefore)
{
    Stdio::Documents limitedDocuments;
    size_t remainingBytes { remainingBytesBefore };
    int printedLines { printedLinesBefore };
    int omittedLines { 0 };
    char lastByte { static_cast<char> (Chars::newline) };

    for (auto& document : documents)
    {
        const auto bytes { document->getBytes() };
        const auto keptLength { bytes.size() <= remainingBytes ? bytes.size() : getKeptLength (bytes, remainingBytes) };
        printedLines += PageRanges::getLineCount (bytes.substr (0, keptLength));
        omittedLines += PageRanges::getLineCount (bytes.substr (keptLength));
        remainingBytes = keptLength == bytes.size() ? remainingBytes - keptLength : 0;

        if (keptLength > 0)
            lastByte = bytes.at (keptLength - 1);

        if (bytes.empty() or keptLength > 0)
            limitedDocuments.add (keptLength == bytes.size() ? std::move (document) : TextDocument::fromDocument (std::move (document), bytes.substr (0, keptLength)));
    }

    if (omittedLines > 0 and lastByte != static_cast<char> (Chars::newline))
        limitedDocuments.add (TextDocument::fromView (Stdio::newline, {}));

    return { std::move (limitedDocuments), remainingBytes, printedLines, omittedLines };
}

static std::tuple<jam::Array<jam::Result>, size_t, int, int> getLimitedFailures (jam::Array<jam::Result> failures, size_t remainingBytesBefore, int printedLinesBefore)
{
    jam::Array<jam::Result> limitedFailures;
    size_t remainingBytes { remainingBytesBefore };
    int printedLines { printedLinesBefore };
    int omittedLines { 0 };

    for (auto& failure : failures)
    {
        size_t numBytes { 0 };
        int numLines { 0 };
        Stdio::applyToPieces (failure, [&numBytes, &numLines] (std::string_view piece)
        {
            numBytes += piece.size();
            numLines += static_cast<int> (jam::simd::countByte (piece.data(), piece.size(), static_cast<char> (Chars::newline)));
        });

        if (numBytes <= remainingBytes)
        {
            limitedFailures.add (std::move (failure));
            remainingBytes -= numBytes;
            printedLines += numLines;
        }
        else
        {
            remainingBytes = 0;
            omittedLines += numLines;
        }
    }

    return { std::move (limitedFailures), remainingBytes, printedLines, omittedLines };
}

std::tuple<Stdio::Output, size_t, int, int> Stdio::getLimitedOutput (Output output, size_t remainingBytesBefore, int printedLinesBefore)
{
    auto& [exitCode, documents, failures, errorDocuments] { output };
    jam::ignoreUnused (exitCode, failures, errorDocuments);
    auto [limitedDocuments, remainingBytes, printedLines, omittedLines] { getLimitedDocuments (std::move (documents), remainingBytesBefore, printedLinesBefore) };

    if (omittedLines > 0)
        limitedDocuments.add (TextDocument::fromText (getDiagnostic (text::Diagnostics::summaryOutputLimit, printedLines, text::Diagnostics::linesPrinted, omittedLines, text::Diagnostics::omittedToPrintAll), {}));

    documents = std::move (limitedDocuments);
    return { std::move (output), remainingBytes, printedLines, omittedLines };
}

Stdio::Output Stdio::getReplyOutput (Output output)
{
    auto& [exitCode, documents, failures, errorDocuments] { output };
    jam::ignoreUnused (exitCode);
    auto [limitedErrorDocuments, errorDocumentBytes, errorDocumentLines, omittedErrorDocumentLines] { getLimitedDocuments (std::move (errorDocuments), replyLimitBytes, 0) };
    auto [limitedFailures, remainingBytes, printedErrorLines, omittedFailureLines] { getLimitedFailures (std::move (failures), errorDocumentBytes, errorDocumentLines) };
    auto [limitedDocuments, unusedBytes, printedLines, omittedLines] { getLimitedDocuments (std::move (documents), remainingBytes, 0) };
    jam::ignoreUnused (unusedBytes);
    const int omittedErrorLines { omittedErrorDocumentLines + omittedFailureLines };

    if (omittedErrorLines > 0)
        limitedFailures.add (fail (text::Diagnostics::summaryOutputLimit, printedErrorLines, text::Diagnostics::linesPrinted, omittedErrorLines, text::Diagnostics::omittedFromReply, static_cast<int> (replyLimitBytes), text::Diagnostics::replyLimitUnit));

    if (omittedLines > 0)
        limitedDocuments.add (TextDocument::fromText (getDiagnostic (text::Diagnostics::summaryOutputLimit, printedLines, text::Diagnostics::linesPrinted, omittedLines, text::Diagnostics::omittedFromReply, static_cast<int> (replyLimitBytes), text::Diagnostics::replyLimitUnit), {}));

    errorDocuments = std::move (limitedErrorDocuments);
    failures = std::move (limitedFailures);
    documents = std::move (limitedDocuments);
    return output;
}

Stdio::Output Stdio::getOutput (int exitCode, Documents documents, jam::Array<jam::Result> failures, Documents errorDocuments)
{
    return { exitCode, std::move (documents), std::move (failures), std::move (errorDocuments) };
}

Stdio::Documents Stdio::getDocuments (jam::String&& text)
{
    Documents documents;

    if (text.isNotEmpty())
        documents.add (TextDocument::fromText (std::move (text), {}));

    return documents;
}

Stdio::Documents Stdio::getDocuments (jam::MemoryBlock&& block)
{
    Documents documents;

    if (not block.isEmpty())
        documents.add (TextDocument::fromBlock (std::move (block), {}));

    return documents;
}

void Stdio::addDocuments (Documents& documents, Documents&& addedDocuments)
{
    if (documents.isEmpty())
    {
        documents = std::move (addedDocuments);
    }
    else
    {
        for (auto& document : addedDocuments)
            documents.add (std::move (document));
    }
}

Stdio::Output Stdio::getFailure (const jam::Result& status)
{
    jam::Array<jam::Result> failures;
    failures.add (status);
    return getOutput (exitError, {}, std::move (failures));
}

void Stdio::appendPiece (jam::String& message, std::string_view piece)
{
    jam::String::appendBytes (message, piece);
}

void Stdio::appendPiece (jam::String& message, int piece)
{
    jam::String::appendDecimal (message, piece);
}

void Stdio::appendPiece (jam::String& message, char32_t piece)
{
    jam::Codec::Utf8::appendEncoded (message, piece);
}

void Stdio::appendPiece (jam::String& message, const jam::Result& piece)
{
    jam::String::appendBytes (message, jam::Strings::getView (piece.getErrorMessage()));
}

jam::Result Stdio::getFirstFailure (const jam::Array<jam::Result>& statuses)
{
    for (int index { 0 }; index < statuses.size(); ++index)
    {
        if (statuses.at (index).failed())
            return statuses.at (index);
    }

    return jam::Result::ok();
}

int Stdio::write (const Output& output)
{
    const auto& [exitCode, documents, failures, errorDocuments] { output };
    StandardStream standardOutput { StandardStream::output };

    for (const auto& document : documents)
    {
        const auto text { document->getBytes() };
        standardOutput.write (text.data(), text.size());
    }

    standardOutput.flush();

    StandardStream standardError { StandardStream::error };
    const auto writeToStandardError { [&standardError] (std::string_view piece)
    {
        standardError.write (piece.data(), piece.size());
    } };

    for (const auto& errorDocument : errorDocuments)
        writeToStandardError (errorDocument->getBytes());

    for (const auto& failure : failures)
        applyToPieces (failure, writeToStandardError);

    const auto& standardOutputStatus { standardOutput.getStatus() };

    if (standardOutputStatus.failed())
        applyToPieces (standardOutputStatus, writeToStandardError);

    standardError.flush();
    return standardOutputStatus.failed() ? exitError : exitCode;
}
