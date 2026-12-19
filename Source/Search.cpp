#include "Search.h"
#include "Input.h"
#include "Jobs.h"
#include "MatchWriter.h"
#include "StandardStream.h"
#include "Stdio.h"
#include "TextDocument.h"
#include "generated/Generated.h"

static constexpr int initialLineNumber { 1 };

static jam::String getFormattedCountOutput (std::string_view displayPath,
                                            int matchCount,
                                            bool isShowingPathPrefix)
{
    jam::String output;

    if (isShowingPathPrefix)
    {
        jam::String::appendBytes (output, displayPath);
        jam::Codec::Utf8::appendEncoded (output, Chars::colon);
    }

    jam::String::appendDecimal (output, matchCount);
    jam::Codec::Utf8::appendEncoded (output, Chars::newline);
    return output;
}

static std::tuple<jam::Result, int, Stdio::Documents> getCountOutcome (std::string_view displayPath,
                                                                       int matchCount,
                                                                       bool isExplicit,
                                                                       bool isShowingPathPrefix)
{
    if (isExplicit or matchCount > 0)
        return { jam::Result::ok(), matchCount, Stdio::getDocuments (getFormattedCountOutput (displayPath, matchCount, isShowingPathPrefix)) };

    return { jam::Result::ok(), 0, Stdio::Documents {} };
}

static std::pair<jam::Result, bool> getLineMatch (const Pattern& pattern,
                                                  std::string_view line,
                                                  bool isPossible,
                                                  jam::RegExpAutomaton& automaton)
{
    if (not isPossible) return { jam::Result::ok(), false };

    if (pattern.isConfirmed()) return { jam::Result::ok(), true };

    return pattern.hasMatch (line, automaton);
}

static jam::Array<size_t> getChunkEnds (std::string_view bytes)
{
    static constexpr size_t chunkSize { 1024 * 1024 };
    jam::Array<size_t> chunkEnds;
    size_t chunkStart { 0 };

    while (chunkStart < bytes.size())
    {
        const size_t targetEnd { std::min (chunkStart + chunkSize, bytes.size()) };
        const size_t newlinePos { jam::simd::findByte (bytes.data(), bytes.size(), targetEnd - 1, static_cast<char> (Chars::newline)) };
        chunkStart = newlinePos < bytes.size() ? newlinePos + 1 : bytes.size();
        chunkEnds.add (chunkStart);
    }

    return chunkEnds;
}

static std::string_view getChunk (std::string_view bytes, const jam::Array<size_t>& chunkEnds, int chunkIndex)
{
    const size_t chunkStart { chunkIndex == 0 ? size_t { 0 } : chunkEnds.at (chunkIndex - 1) };
    return bytes.substr (chunkStart, chunkEnds.at (chunkIndex) - chunkStart);
}

Search::Search (const Arguments& arguments, int newBeforeContext, int newAfterContext, int newAfterLine, jam::Range<int> newLineRange)
    : isQuiet (arguments.contains (Id::quietOption)),
      isFilesWithMatches (arguments.contains (Id::filesWithMatchesOption)),
      isCount (arguments.contains (Id::countOption)),
      isOnlyMatching (arguments.contains (Id::onlyMatchingOption)),
      isInvert (arguments.contains (Id::invertOption)),
      isFirst (arguments.contains (Id::firstOption)),
      isShowingLineNumber (not arguments.contains (Id::noLineNumberOption)),
      isShowingHash (arguments.contains (Id::hashOption)),
      isText (arguments.contains (Id::textOption)),
      beforeContext (newBeforeContext),
      afterContext (newAfterContext),
      afterLine (newAfterLine),
      lineRange (newLineRange)
{
}

std::tuple<jam::Result, int, Stdio::Documents> Search::run (std::string_view bytes,
                                                             std::string_view displayPath,
                                                             const Pattern& pattern,
                                                             jam::RegExpAutomaton& automaton,
                                                             bool isExplicit,
                                                             bool isShowingPathPrefix) const
{
    if (isChunkedSearch (bytes.size()))
        return runChunks (bytes, displayPath, pattern, isExplicit, isShowingPathPrefix);

    const bool isRangeBounded { lineRange.getEnd() != Arguments::openRangeEnd };
    const std::string_view rangeBytes { isRangeBounded ? TextDocument::getLeadingLines (bytes, lineRange.getEnd() - 1 + std::min (afterContext, Arguments::openRangeEnd - lineRange.getEnd())) : bytes };
    auto [searchResult, searchCount, searchOutput, searchedSize] { runLines (rangeBytes, displayPath, pattern, automaton, isShowingPathPrefix, initialLineNumber) };
    const bool isBinaryRelevant { isExplicit or isCount or searchResult.failed() or searchCount > 0 };

    if (isBinaryRelevant and not isText and TextDocument::isBinary (rangeBytes.substr (0, searchedSize)))
        return { TextDocument::getBinaryStatus (displayPath, isExplicit), 0, Stdio::Documents {} };

    if (searchResult.failed())
        return { std::move (searchResult), 0, Stdio::Documents {} };

    if (isCount and not isQuiet and not isFilesWithMatches)
        return getCountOutcome (displayPath, searchCount, isExplicit, isShowingPathPrefix);

    return { std::move (searchResult), searchCount, Stdio::getDocuments (std::move (searchOutput)) };
}

std::tuple<jam::Result, int, Stdio::Documents> Search::runFile (const jam::File& file,
                                                                 std::string_view displayPath,
                                                                 const Pattern& pattern,
                                                                 jam::RegExpAutomaton& automaton,
                                                                 bool isExplicit,
                                                                 bool isShowingPathPrefix,
                                                                 const Input::Source& source) const
{
    const auto [inputStatus, input] { TextDocument::getInput (file, displayPath, Input::maxBufferedReadSize, source) };

    if (inputStatus.failed())
        return { inputStatus, 0, Stdio::Documents {} };

    if (input->getBytes().empty())
        return getEmptyFileOutcome (displayPath, isExplicit, isShowingPathPrefix);

    return run (input->getBytes(), displayPath, pattern, automaton, isExplicit, isShowingPathPrefix);
}

std::tuple<jam::Result, int, Stdio::Documents, size_t> Search::runStream (const Pattern& pattern) const
{
    static constexpr size_t initialCapacity { 256 * 1024 };
    const bool isStoppingAtFirst { isQuiet or isFilesWithMatches or isFirst };
    const bool isNumbered { isShowingLineNumber or isShowingHash or afterLine > 0 or lineRange.getStart() != 1 or lineRange.getEnd() != Arguments::openRangeEnd };
    jam::RegExpAutomaton automaton;
    size_t capacity { initialCapacity };
    jam::MemoryBlock buffer { capacity };
    size_t size { 0 };
    size_t readSize { 0 };
    int lineNumber { initialLineNumber };
    int matchCount { 0 };
    Stdio::Documents documents;
    int64_t numRead { 1 };

    while (numRead > 0 and lineNumber < lineRange.getEnd() and not (isStoppingAtFirst and matchCount > 0))
    {
        numRead = StandardStream::read (static_cast<char*> (buffer.getData()) + size, capacity - size);

        if (numRead < 0)
            return { Stdio::fail (text::Diagnostics::failStandardInput), 0, Stdio::Documents {}, readSize };

        size += static_cast<size_t> (numRead);
        readSize += static_cast<size_t> (numRead);
        const std::string_view pending { static_cast<const char*> (buffer.getData()), size };
        const size_t lastNewline { pending.substr (size - static_cast<size_t> (numRead)).rfind (static_cast<char> (Chars::newline)) };
        const size_t completeSize { lastNewline == std::string_view::npos ? size_t { 0 } : (size - static_cast<size_t> (numRead)) + lastNewline + 1 };
        const std::string_view chunk { pending.substr (0, numRead == 0 ? size : completeSize) };

        if (not chunk.empty())
        {
            const std::string_view rangeChunk { lineRange.getEnd() == Arguments::openRangeEnd ? chunk : TextDocument::getLeadingLines (chunk, lineRange.getEnd() - lineNumber) };
            auto [chunkStatus, chunkMatches, chunkOutput, searchedSize] { runLines (rangeChunk, Id::stdinPath, pattern, automaton, false, lineNumber) };

            if (not isText and TextDocument::isBinary (rangeChunk.substr (0, searchedSize)))
            {
                return { TextDocument::getBinaryStatus (Id::stdinPath, true), 0, Stdio::Documents {}, readSize };
            }

            if (chunkStatus.failed())
                return { chunkStatus, 0, Stdio::Documents {}, readSize };

            matchCount += chunkMatches;

            if (chunkOutput.isNotEmpty())
                documents.add (TextDocument::fromText (std::move (chunkOutput), {}));

            if (isNumbered)
                lineNumber += static_cast<int> (jam::simd::countByte (chunk.data(), chunk.size(), static_cast<char> (Chars::newline)));

            size -= chunk.size();
            std::memmove (buffer.getData(), static_cast<const char*> (buffer.getData()) + chunk.size(), size);
        }
        else if (size == capacity)
        {
            capacity *= 2;
            buffer.setSize (capacity, false);
        }
    }

    if (isCount and not isQuiet and not isFilesWithMatches)
        return { jam::Result::ok(), matchCount, Stdio::getDocuments (getFormattedCountOutput (Id::stdinPath, matchCount, false)), readSize };

    return { jam::Result::ok(), matchCount, std::move (documents), readSize };
}

std::tuple<jam::Result, int, jam::String, size_t> Search::runLines (std::string_view bytes,
                                                                     std::string_view displayPath,
                                                                     const Pattern& pattern,
                                                                     jam::RegExpAutomaton& automaton,
                                                                     bool isShowingPathPrefix,
                                                                     int firstLineNumber) const
{
    const bool isLineLimited { afterLine > 0 or lineRange.getStart() != 1 or lineRange.getEnd() != Arguments::openRangeEnd };
    const bool isLineAppended { not isCount and not (isInvert and isOnlyMatching) };
    MatchWriter writer { bytes, displayPath, beforeContext, afterContext, isOnlyMatching, isShowingPathPrefix, isShowingLineNumber, isShowingHash, firstLineNumber };
    size_t cursor { 0 };
    const bool isInvertFirst { isInvert and (isQuiet or isFilesWithMatches or isFirst) };
    size_t invertCandidate { isInvert and not isInvertFirst ? pattern.findCandidate (bytes, 0, automaton) : bytes.size() };
    int matchCount { 0 };
    size_t searchedSize { bytes.size() };

    while (cursor < bytes.size())
    {
        const size_t pos { isInvert ? cursor : pattern.findCandidate (bytes, cursor, automaton) };

        if (pos >= bytes.size())
            break;

        const std::string_view lineHead { bytes.substr (cursor, pos - cursor) };
        const size_t lineNewlinePos { lineHead.rfind (static_cast<char> (Chars::newline)) };
        const size_t lineStart { lineNewlinePos == std::string_view::npos ? cursor : cursor + lineNewlinePos + 1 };
        const size_t newlinePos { jam::simd::findByte (bytes.data(), bytes.size(), pos, static_cast<char> (Chars::newline)) };
        const std::string_view line { TextDocument::getLine (bytes, lineStart, newlinePos) };
        const size_t lineEnd { newlinePos < bytes.size() ? newlinePos + 1 : bytes.size() };

        if (isLineLimited)
            writer.setLineNumber (lineStart);

        const int lineNumber { isLineLimited ? writer.getLineNumber() : firstLineNumber };

        if (isInvertFirst)
            invertCandidate = pattern.findCandidate (bytes.substr (0, lineEnd), lineStart, automaton);
        else if (isInvert and invertCandidate < lineStart)
            invertCandidate = pattern.findCandidate (bytes, lineStart, automaton);

        const size_t candidate { isInvert ? invertCandidate : pos };
        const bool isPossible { candidate < bytes.size() and candidate <= newlinePos };

        if (lineNumber >= lineRange.getEnd())
        {
            searchedSize = lineStart;
            break;
        }

        if (lineNumber > afterLine and lineRange.contains (lineNumber))
        {
            const auto [matchResult, isMatching] { getLineMatch (pattern, line, isPossible, automaton) };

            if (matchResult.failed())
                return { matchResult, 0, {}, lineEnd };

            if (isMatching != isInvert)
            {
                ++matchCount;

                if (isQuiet)
                    return { jam::Result::ok(), 1, {}, lineEnd };

                if (isFilesWithMatches)
                {
                    jam::String output;
                    jam::String::appendBytes (output, displayPath);
                    jam::Codec::Utf8::appendEncoded (output, Chars::newline);
                    return { jam::Result::ok(), 1, std::move (output), lineEnd };
                }

                if (isLineAppended)
                {
                    const auto appendResult { writer.addMatch (pattern, lineStart, newlinePos) };

                    if (appendResult.failed())
                        return { appendResult, 0, {}, lineEnd };
                }

                if (isFirst)
                {
                    searchedSize = lineEnd;
                    break;
                }
            }
        }

        cursor = lineEnd;
    }

    if (isQuiet or isFilesWithMatches)
        return { jam::Result::ok(), matchCount, {}, searchedSize };

    auto output { writer.removeOutput() };
    return { jam::Result::ok(), matchCount, std::move (output), std::max (searchedSize, writer.getPrintedSize()) };
}

std::tuple<jam::Result, int, Stdio::Documents> Search::runChunks (std::string_view bytes,
                                                                    std::string_view displayPath,
                                                                    const Pattern& pattern,
                                                                    bool isExplicit,
                                                                    bool isShowingPathPrefix) const
{
    const auto chunkEnds (getChunkEnds (bytes));
    const int chunkCount { chunkEnds.size() };
    jam::Array<size_t> newlineCounts;
    newlineCounts.resize (chunkCount);
    jam::Array<bool> nulFlags;
    nulFlags.resize (chunkCount);

    Jobs::run (chunkCount, [this, bytes, &chunkEnds, &newlineCounts, &nulFlags] (int index)
    {
        const std::string_view chunk { getChunk (bytes, chunkEnds, index) };
        newlineCounts.at (index) = jam::simd::countByte (chunk.data(), chunk.size(), static_cast<char> (Chars::newline));
        nulFlags.at (index) = not isText and TextDocument::isBinary (chunk);
    });

    bool hasNul { false };
    jam::Array<int> firstLineNumbers;
    firstLineNumbers.ensureStorageAllocated (chunkCount);
    int nextLineNumber { initialLineNumber };

    for (int index { 0 }; index < chunkCount; ++index)
    {
        hasNul = hasNul or nulFlags.at (index);
        firstLineNumbers.add (nextLineNumber);
        nextLineNumber += static_cast<int> (newlineCounts.at (index));
    }

    if ((isExplicit or isCount) and hasNul)
        return { TextDocument::getBinaryStatus (displayPath, isExplicit), 0, Stdio::Documents {} };

    jam::Array<std::tuple<jam::Result, int, jam::String, size_t>> chunkOutcomes;
    chunkOutcomes.insertMultiple (0, { jam::Result::ok(), 0, jam::String {}, size_t { 0 } }, chunkCount);

    Jobs::run (chunkCount, [this, bytes, displayPath, &pattern, isShowingPathPrefix, &chunkEnds, &firstLineNumbers, &chunkOutcomes] (int index)
    {
        jam::RegExpAutomaton automaton;
        chunkOutcomes.at (index) = runLines (getChunk (bytes, chunkEnds, index),
                                             displayPath,
                                             pattern,
                                             automaton,
                                             isShowingPathPrefix,
                                             firstLineNumbers.at (index));
    });

    jam::Result firstFailure { jam::Result::ok() };
    int totalMatches { 0 };

    for (int index { 0 }; index < chunkCount; ++index)
    {
        const auto& [chunkStatus, chunkMatches, chunkOutput, chunkSearchedSize] { chunkOutcomes.at (index) };
        jam::ignoreUnused (chunkOutput, chunkSearchedSize);

        if (chunkStatus.failed() and firstFailure.wasOk())
            firstFailure = chunkStatus;

        totalMatches += chunkMatches;
    }

    if (not isExplicit and not isCount and (firstFailure.failed() or totalMatches > 0) and hasNul)
        return { TextDocument::getBinaryStatus (displayPath, false), 0, Stdio::Documents {} };

    if (firstFailure.failed())
        return { firstFailure, 0, Stdio::Documents {} };

    if (isCount)
        return getCountOutcome (displayPath, totalMatches, isExplicit, isShowingPathPrefix);

    Stdio::Documents documents;

    for (int index { 0 }; index < chunkCount; ++index)
    {
        auto& [chunkStatus, chunkMatches, chunkOutput, chunkSearchedSize] { chunkOutcomes.at (index) };
        jam::ignoreUnused (chunkStatus, chunkMatches, chunkSearchedSize);

        if (chunkOutput.isNotEmpty())
            documents.add (TextDocument::fromText (std::move (chunkOutput), {}));
    }

    return { jam::Result::ok(), totalMatches, std::move (documents) };
}

std::tuple<jam::Result, int, Stdio::Documents> Search::getEmptyFileOutcome (std::string_view displayPath,
                                                                             bool isExplicit,
                                                                             bool isShowingPathPrefix) const
{
    if (isCount and not isQuiet and not isFilesWithMatches)
        return getCountOutcome (displayPath, 0, isExplicit, isShowingPathPrefix);

    return { jam::Result::ok(), 0, Stdio::Documents {} };
}

bool Search::isChunkedSearch (size_t size) const noexcept
{
    static constexpr size_t chunkedSearchSize { 4 * 1024 * 1024 };

    return size >= chunkedSearchSize
       and beforeContext == 0
       and afterContext == 0
       and not isFirst
       and not isQuiet
       and not isFilesWithMatches
       and afterLine == 0
       and lineRange.getStart() == 1
       and lineRange.getEnd() == Arguments::openRangeEnd;
}

bool Search::isStreamSearch() const noexcept
{
    return beforeContext == 0 and afterContext == 0;
}
