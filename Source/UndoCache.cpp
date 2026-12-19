#include "UndoCache.h"
#include "Jobs.h"
#include "Paths.h"
#include "Stdio.h"
#include "Writer.h"
#include "generated/Generated.h"
#include <chrono>
#include <ctime>

static constexpr int hashesPerFile { 2 };

static jam::String getRecordName (std::string_view transactionId)
{
    return jam::String { transactionId } + Id::recordSuffix;
}

static jam::Strings getSortedIds (const jam::File& directory)
{
    jam::Strings ids;

    Paths::applyToFileNames (directory, [&ids] (std::string_view name)
    {
        if (name.size() > Id::recordSuffix.size() and name.substr (name.size() - Id::recordSuffix.size()).compare (Id::recordSuffix) == 0)
            ids.add (name.substr (0, name.size() - Id::recordSuffix.size()));
    });

    ids.sort (false);
    return ids;
}

static jam::Result writeBlob (const jam::File& blobFile, const StagedFile& stagedFile)
{
    if (not stagedFile.isExisting())
        return jam::Result::ok();

    if (jam::File::isSwappable (stagedFile.getTargetFile(), blobFile.getParentDirectory()))
        return Writer::toStagedFile (blobFile, stagedFile.getTargetFile(), stagedFile.getPlannedBytes());

    return Writer::toNewFile (blobFile, stagedFile.getOriginalBytes());
}

static jam::Array<jam::String> getContentHashes (const jam::Array<StagedFile>& stagedFiles)
{
    static constexpr size_t parallelHashSize { 256 * 1024 };
    const int fileCount { stagedFiles.size() };
    const int hashCount { fileCount * hashesPerFile };
    jam::Array<jam::String> hashes;
    hashes.resize (hashCount);
    size_t byteCount { 0 };

    for (int index { 0 }; index < fileCount; ++index)
        byteCount += stagedFiles.at (index).getOriginalBytes().size() + stagedFiles.at (index).getPlannedBytes().size();

    const auto setHash { [&hashes, &stagedFiles] (int index)
    {
        const int fileIndex { index / hashesPerFile };
        const auto& stagedFile { stagedFiles.at (fileIndex) };
        const std::string_view contents { index % hashesPerFile == 0 ? stagedFile.getOriginalBytes()
                                                                     : stagedFile.getPlannedBytes() };
        hashes.at (index) = jam::Codec::Sha256::hashHex (contents);
    } };

    if (byteCount >= parallelHashSize)
    {
        Jobs::run (hashCount, setHash);
    }
    else
    {
        for (int index { 0 }; index < hashCount; ++index)
            setHash (index);
    }

    return hashes;
}

static void appendStringMember (jam::OutputStream& json,
                                std::string_view key,
                                int index,
                                std::string_view value)
{
    jam::JsonWriter::appendKey (json, key, index);
    jam::JsonWriter::appendString (json, value, jam::JsonWriter::Encoding::utf8);
}

static void appendFolderEntries (jam::OutputStream& entries, const jam::Array<jam::File>& folders)
{
    for (int index { 0 }; index < folders.size(); ++index)
    {
        jam::JsonWriter::appendSeparator (entries, index);
        jam::JsonWriter::appendString (entries, jam::Strings::getView (folders.at (index).getFullPathName()), jam::JsonWriter::Encoding::utf8);
    }
}

static void appendFileEntries (jam::OutputStream& entries,
                               const jam::Array<StagedFile>& stagedFiles,
                               const jam::Array<jam::String>& hashes)
{
    for (int index { 0 }; index < stagedFiles.size(); ++index)
    {
        const int hashIndex { index * hashesPerFile };
        jam::JsonWriter::appendSeparator (entries, index);
        jam::JsonWriter::appendObject (entries,
            [&stagedFiles, &hashes, index, hashIndex] (jam::OutputStream& entry)
            {
                const auto& stagedFile { stagedFiles.at (index) };
                const bool isExisting { stagedFile.isExisting() };
                const int postHashMember { isExisting ? 3 : 2 };
                appendStringMember (entry, jam::Strings::getView (Id::path.toString()), 0, jam::Strings::getView (stagedFile.getTargetFile().getFullPathName()));
                jam::JsonWriter::appendKey (entry, Id::existing, 1);
                jam::JsonWriter::appendBoolean (entry, isExisting);

                if (isExisting)
                    appendStringMember (entry, Id::preHash, 2, hashes.at (hashIndex));

                appendStringMember (entry, Id::postHash, postHashMember, hashes.at (hashIndex + 1));
                jam::JsonWriter::appendKey (entry, Id::executable, postHashMember + 1);
                jam::JsonWriter::appendBoolean (entry, stagedFile.isExecutable());
            });
    }
}

static void appendTwoDigits (jam::String& text, int value)
{
    static constexpr int firstTwoDigitValue { 10 };

    if (value < firstTwoDigitValue)
        jam::Codec::Utf8::appendEncoded (text, Chars::zero);

    jam::String::appendDecimal (text, value);
}

static jam::String getUtcText (const std::tm& utc, std::string_view dateSeparator, std::string_view timeSeparator)
{
    static constexpr int firstYear { 1900 };
    jam::String text;
    jam::String::appendDecimal (text, utc.tm_year + firstYear);
    jam::String::appendBytes (text, dateSeparator);
    appendTwoDigits (text, utc.tm_mon + 1);
    jam::String::appendBytes (text, dateSeparator);
    appendTwoDigits (text, utc.tm_mday);
    jam::Codec::Utf8::appendEncoded (text, Chars::upperT);
    appendTwoDigits (text, utc.tm_hour);
    jam::String::appendBytes (text, timeSeparator);
    appendTwoDigits (text, utc.tm_min);
    jam::String::appendBytes (text, timeSeparator);
    appendTwoDigits (text, utc.tm_sec);
    return text;
}

static bool hasTypedMembers (const jam::JsonDocument& doc,
                             const jam::Document::Element& object,
                             std::initializer_list<std::pair<std::string_view, int>> requiredMembers)
{
    for (const auto& [key, expectedType] : requiredMembers)
    {
        if (not doc.contains (object, key) or doc.get (object, key).type != expectedType)
            return false;
    }

    return true;
}

static bool isExistingEntry (const jam::JsonDocument& doc,
                             const jam::Document::Element& entryElement)
{
    return not doc.contains (entryElement, Id::existing) or doc.getBoolean (doc.get (entryElement, Id::existing));
}

static bool isValidFileEntry (const jam::JsonDocument& doc,
                              const jam::Document::Element& filesElement,
                              const jam::Document::Token& entryToken,
                              const jam::File& blobFile)
{
    if (entryToken.type != map::JsonTokenType::object)
        return false;

    const auto* entryElement { doc.getChildByToken (filesElement, entryToken) };

    if (entryElement == nullptr)
        return false;

    if (doc.contains (*entryElement, Id::existing) and doc.get (*entryElement, Id::existing).type != map::JsonTokenType::boolean)
        return false;

    if (isExistingEntry (doc, *entryElement))
    {
        return hasTypedMembers (doc, *entryElement, {
                   { jam::Strings::getView (Id::path.toString()), map::JsonTokenType::string },
                   { Id::preHash, map::JsonTokenType::string },
                   { Id::postHash, map::JsonTokenType::string },
                   { Id::executable, map::JsonTokenType::boolean } })
               and blobFile.existsAsFile();
    }

    return hasTypedMembers (doc, *entryElement, {
               { jam::Strings::getView (Id::path.toString()), map::JsonTokenType::string },
               { Id::postHash, map::JsonTokenType::string },
               { Id::executable, map::JsonTokenType::boolean } })
           and not blobFile.existsAsFile();
}

static bool isValidFilesArray (const jam::JsonDocument& doc,
                               const jam::Document::Element& rootElement,
                               std::string_view transactionId)
{
    const auto& filesToken { doc.get (rootElement, Id::files) };
    const auto* filesElement { doc.getChildByToken (rootElement, filesToken) };

    if (filesElement == nullptr)
        return false;

    const auto& entryTokens { *filesElement->get<jam::Document::Tokens> (Id::tokens) };

    for (int index { 0 }; index < entryTokens.size(); ++index)
        if (not isValidFileEntry (doc, *filesElement, entryTokens.at (index), UndoCache::getBlobFile (transactionId, index)))
            return false;

    return true;
}

static bool isValidFoldersArray (const jam::JsonDocument& doc,
                                 const jam::Document::Element& rootElement)
{
    if (not doc.contains (rootElement, Id::folders))
        return true;

    const auto& foldersToken { doc.get (rootElement, Id::folders) };

    if (foldersToken.type != map::JsonTokenType::array)
        return false;

    const auto* foldersElement { doc.getChildByToken (rootElement, foldersToken) };

    if (foldersElement == nullptr)
        return false;

    const auto& folderTokens { *foldersElement->get<jam::Document::Tokens> (Id::tokens) };

    for (int index { 0 }; index < folderTokens.size(); ++index)
        if (folderTokens.at (index).type != map::JsonTokenType::string)
            return false;

    return true;
}

static bool isValidTransactionDocument (const jam::JsonDocument& doc,
                                        std::string_view transactionId)
{
    const auto& rootToken { doc.getValue() };

    if (rootToken.type != map::JsonTokenType::object)
        return false;

    const auto* rootElement { doc.getChildByToken (*doc.getRoot(), rootToken) };

    if (rootElement == nullptr
        or not hasTypedMembers (doc, *rootElement, {
            { Id::timestamp, map::JsonTokenType::string },
            { Id::transactionCommand, map::JsonTokenType::string },
            { Id::files, map::JsonTokenType::array } }))
    {
        return false;
    }

    return isValidFoldersArray (doc, *rootElement) and isValidFilesArray (doc, *rootElement, transactionId);
}

static std::pair<jam::Result, std::unique_ptr<jam::JsonDocument>> getCorruptResult (std::string_view transactionId)
{
    const jam::String recordName { getRecordName (transactionId) };
    return { Stdio::fail (text::Diagnostics::failUndoCorrupt,
                          transactionId,
                          jam::Strings::getView (Id::diagnosticSeparator),
                          recordName),
             nullptr };
}

static jam::File getApplicationDirectory()
{
    return jam::File::getUserApplicationDataDirectory().getChildFile (ProjectInfo::projectName);
}

static jam::File getDirectory()
{
    return getApplicationDirectory().getChildFile (Id::undoFolder.data());
}

static jam::File getPendingDirectory()
{
    return getApplicationDirectory().getChildFile (Id::pendingFolder.data());
}

static jam::File getPendingFile (std::string_view transactionId)
{
    return getPendingDirectory().getChildFile (getRecordName (transactionId));
}

jam::File UndoCache::getBlobDirectory()
{
    return getApplicationDirectory().getChildFile (Id::blobFolder.data());
}

static jam::File getRecordFile (std::string_view transactionId)
{
    const auto pendingFile { getPendingFile (transactionId) };

    if (pendingFile.getSize() > 0)
        return pendingFile;

    return getDirectory().getChildFile (getRecordName (transactionId));
}

jam::File UndoCache::getBlobFile (std::string_view transactionId, int index)
{
    jam::String blobName;
    jam::String::appendBytes (blobName, transactionId);
    jam::Codec::Utf8::appendEncoded (blobName, Chars::dash);
    jam::String::appendDecimal (blobName, index);
    jam::String::appendBytes (blobName, Id::blobSuffix);
    return getBlobDirectory().getChildFile (blobName);
}

jam::Result UndoCache::publishTransaction (std::string_view transactionId)
{
    if (jam::File::moveFileTo (getPendingFile (transactionId), getDirectory().getChildFile (getRecordName (transactionId))))
        return jam::Result::ok();

    return Stdio::fail (text::Diagnostics::failUndoPending, transactionId, text::Diagnostics::undoPending);
}

std::pair<jam::Result, bool> UndoCache::claimTransaction (std::string_view transactionId, bool isForce)
{
    if (not getPendingDirectory().createDirectory().wasOk())
        return { Writer::getWriteFailure (jam::Strings::getView (getPendingDirectory().getFullPathName()), text::Diagnostics::failOverwriteFailed), false };

    const auto pendingFile { getPendingFile (transactionId) };
    const auto isCreated { jam::File::createNewFile (pendingFile) };

    if (not isCreated.has_value())
        return { Writer::getWriteFailure (jam::Strings::getView (pendingFile.getFullPathName()), text::Diagnostics::failOverwriteFailed), false };

    if (*isCreated)
    {
        if (jam::File::moveFileTo (getDirectory().getChildFile (getRecordName (transactionId)), pendingFile))
            return { jam::Result::ok(), true };

        jam::ignoreUnused (pendingFile.deleteFile());
        return { Stdio::fail (text::Diagnostics::failUndoUnknown, transactionId), false };
    }

    if (isForce)
        return { jam::Result::ok(), false };

    return { Stdio::fail (text::Diagnostics::failUndoPending, transactionId, text::Diagnostics::undoPending), false };
}

static std::pair<jam::Result, jam::String> addPendingFile (std::string_view compactPrefix,
                                                            int64_t firstSuffix)
{
    static constexpr size_t suffixHexLength { 6 };

    for (auto suffix { firstSuffix }; ; ++suffix)
    {
        jam::String suffixHex;
        jam::Codec::Hex::appendEncoded (suffixHex, static_cast<std::uint64_t> (suffix));
        jam::String txId { compactPrefix };

        for (auto padding { suffixHex.size() }; padding < suffixHexLength; ++padding)
            jam::Codec::Utf8::appendEncoded (txId, Chars::zero);

        jam::String::appendBytes (txId, suffixHex);
        const auto pendingFile { getPendingFile (txId) };
        const auto isCreated { jam::File::createNewFile (pendingFile) };

        if (not isCreated.has_value())
            return { Writer::getWriteFailure (jam::Strings::getView (pendingFile.getFullPathName()), text::Diagnostics::failOverwriteFailed), {} };

        if (*isCreated)
        {
            if (not getDirectory().getChildFile (getRecordName (txId)).exists())
                return { jam::Result::ok(), txId };

            jam::ignoreUnused (pendingFile.deleteFile());
        }
    }
}

std::pair<jam::Result, jam::String> UndoCache::addTransaction (std::string_view commandName,
                                                                const jam::Array<StagedFile>& stagedFiles,
                                                                const jam::Array<jam::File>& folders)
{
    static constexpr int64_t microsecondsPerSecond { 1000000 };
    static constexpr std::string_view dateSeparator { "-" };
    static constexpr std::string_view timeSeparator { ":" };

    if (not getDirectory().createDirectory().wasOk()
        or not getPendingDirectory().createDirectory().wasOk()
        or not getBlobDirectory().createDirectory().wasOk())
        return { Writer::getWriteFailure (jam::Strings::getView (getApplicationDirectory().getFullPathName()), text::Diagnostics::failOverwriteFailed), {} };

    const auto now { std::chrono::system_clock::now() };
    const int64_t microseconds { std::chrono::duration_cast<std::chrono::microseconds> (now.time_since_epoch()).count() };
    const auto seconds { microseconds / microsecondsPerSecond };
    const std::time_t time { static_cast<std::time_t> (seconds) };
    std::tm utc {};
#if JAM_WINDOWS
    [[maybe_unused]] const bool hasUtc { gmtime_s (&utc, &time) == 0 };
#else
    [[maybe_unused]] const bool hasUtc { gmtime_r (&time, &utc) != nullptr };
#endif
    EXPECT (hasUtc);
    jam::String compactPrefix { getUtcText (utc, {}, {}) };
    jam::Codec::Utf8::appendEncoded (compactPrefix, Chars::dash);
    jam::String timestamp { getUtcText (utc, dateSeparator, timeSeparator) };
    jam::Codec::Utf8::appendEncoded (timestamp, Chars::upperZ);
    const auto [addStatus, addedId] { addPendingFile (compactPrefix, microseconds % microsecondsPerSecond) };

    if (addStatus.failed())
        return { addStatus, {} };

    const int fileCount { stagedFiles.size() };
    jam::Array<jam::Result> statuses;
    statuses.insertMultiple (0, jam::Result::ok(), fileCount + 1);

    Jobs::run (fileCount + 1, [&statuses, &transactionId = addedId, &timestamp, &commandName, &folders, &stagedFiles, fileCount] (int index)
    {
        if (index == fileCount)
        {
            const auto pendingFile { getPendingFile (transactionId) };
            const auto hashes (getContentHashes (stagedFiles));
            auto recordStatus { Writer::toNewFile (pendingFile, [&stagedFiles, &hashes, &folders, &timestamp, &commandName] (jam::OutputStream& json)
            {
                jam::JsonWriter::appendObject (json, [&stagedFiles, &hashes, &folders, &timestamp, &commandName] (jam::OutputStream& members)
                {
                    appendStringMember (members, Id::timestamp, 0, timestamp);
                    appendStringMember (members, Id::transactionCommand, 1, commandName);
                    jam::JsonWriter::appendKey (members, Id::folders, 2);
                    jam::JsonWriter::appendArray (members, [&folders] (jam::OutputStream& entries)
                    {
                        appendFolderEntries (entries, folders);
                    });
                    jam::JsonWriter::appendKey (members, Id::files, 3);
                    jam::JsonWriter::appendArray (members, [&stagedFiles, &hashes] (jam::OutputStream& entries)
                    {
                        appendFileEntries (entries, stagedFiles, hashes);
                    });
                });

                return true;
            }) };

            statuses.at (index) = recordStatus.wasOk() ? recordStatus : Writer::getWriteFailure (jam::Strings::getView (pendingFile.getFullPathName()), jam::Strings::getView (recordStatus.getErrorMessage()));
        }
        else
        {
            const auto& stagedFile { stagedFiles.at (index) };
            auto blobStatus { writeBlob (getBlobFile (transactionId, index), stagedFile) };

            statuses.at (index) = blobStatus.wasOk() ? blobStatus : Writer::getWriteFailure (stagedFile.getDisplayPath(), jam::Strings::getView (blobStatus.getErrorMessage()));
        }
    });

    const auto firstFailure { Stdio::getFirstFailure (statuses) };

    if (firstFailure.failed())
    {
        for (int blobIndex { 0 }; blobIndex < fileCount; ++blobIndex)
            jam::ignoreUnused (getBlobFile (addedId, blobIndex).deleteFile());

        removeTransaction (addedId);
        return { firstFailure, {} };
    }

    return { jam::Result::ok(), addedId };
}

void UndoCache::applyToTransactions (const std::function<void (std::string_view, const jam::Result&, const jam::JsonDocument*)>& function)
{
    const auto publishedIds (getSortedIds (getDirectory()));
    auto ids (getSortedIds (getPendingDirectory()));
    ids.addArray (publishedIds, 0, -1);
    ids.sort (false);
    ids.removeDuplicates (false);

    for (int index { ids.size() - 1 }; index >= 0; --index)
    {
        const auto transactionId { ids.getView (index) };
        const auto [status, document] { getTransactionDocument (transactionId) };

        if (status.wasOk() or getDirectory().getChildFile (getRecordName (transactionId)).existsAsFile())
            function (transactionId, status, document.get());
    }
}

std::pair<jam::Result, std::unique_ptr<jam::JsonDocument>> UndoCache::getTransactionDocument (std::string_view transactionId)
{
    const auto recordFile { getRecordFile (transactionId) };

    if (not recordFile.existsAsFile())
        return { Stdio::fail (text::Diagnostics::failUndoUnknown, transactionId), nullptr };

    auto doc { jam::JsonDocument::parse (recordFile) };

    if (doc == nullptr or not isValidTransactionDocument (*doc, transactionId))
        return getCorruptResult (transactionId);

    return { jam::Result::ok(), std::move (doc) };
}

static void removeBlobs (std::string_view transactionId)
{
    jam::Strings blobNames;

    Paths::applyToFileNames (UndoCache::getBlobDirectory(), [&blobNames, &transactionId] (std::string_view name)
    {
        if (name.size() > transactionId.size() and name.substr (0, transactionId.size()).compare (transactionId) == 0)
            blobNames.add (name);
    });

    for (int index { 0 }; index < blobNames.size(); ++index)
        jam::ignoreUnused (UndoCache::getBlobDirectory().getChildFile (jam::String { blobNames.getView (index) }).deleteFile());
}

void UndoCache::removeTransaction (std::string_view transactionId)
{
    jam::ignoreUnused (getPendingFile (transactionId).deleteFile());
    jam::ignoreUnused (getDirectory().getChildFile (getRecordName (transactionId)).deleteFile());
    removeBlobs (transactionId);
}

void UndoCache::removeOldestTransactions()
{
    static constexpr int maxTransactions { 32 };
    const auto directory { getDirectory() };
    const auto ids (getSortedIds (directory));
    const auto excessCount { ids.size() - maxTransactions };

    for (int index { 0 }; index < excessCount; ++index)
    {
        const auto transactionId { ids.getView (index) };

        if (directory.getChildFile (getRecordName (transactionId)).deleteFile())
            removeBlobs (transactionId);
    }
}
