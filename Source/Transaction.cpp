#include "Transaction.h"
#include "Stdio.h"
#include "UndoCache.h"
#include "Writer.h"
#include "generated/Generated.h"

Transaction::Transaction (std::string_view newCommandName)
    : commandName (newCommandName)
{
}

bool Transaction::addTarget (const jam::File& targetFile)
{
    const auto [targetEntry, isInserted] { targetFiles.insert (targetFile) };
    jam::ignoreUnused (targetEntry);
    return isInserted;
}

jam::Result Transaction::addFile (const jam::File& targetFile,
                                   std::unique_ptr<TextDocument> originalDocument,
                                   LineDiff diff,
                                   int fileEditCount)
{
    EXPECT (originalDocument != nullptr);

    if (fileEditCount > 0)
    {
        totalEditCount += fileEditCount;

        if (originalDocument->getBytes().compare (diff.getPlannedBytes()) != 0)
        {
            const auto writeStatus { Writer::getWriteStatus (targetFile, originalDocument->getDisplayPath()) };

            if (writeStatus.failed())
                return writeStatus;

            stagedFiles.add (StagedFile (targetFile, std::move (originalDocument), std::move (diff), stagedFiles.size()));
        }
    }

    return jam::Result::ok();
}

jam::Result Transaction::addFile (const jam::File& targetFile,
                                   std::unique_ptr<TextDocument> originalDocument,
                                   std::unique_ptr<TextDocument> plannedDocument,
                                   bool isExisting,
                                   int fileEditCount)
{
    EXPECT (originalDocument != nullptr);
    EXPECT (plannedDocument != nullptr);
    totalEditCount += fileEditCount;

    if (not isExisting or originalDocument->getBytes().compare (plannedDocument->getBytes()) != 0)
    {
        const auto writeStatus { Writer::getWriteStatus (targetFile, originalDocument->getDisplayPath()) };

        if (writeStatus.failed())
            return writeStatus;

        stagedFiles.add (StagedFile (targetFile, std::move (originalDocument), std::move (plannedDocument), jam::File::isExecutable (targetFile), isExisting, true, stagedFiles.size()));
    }

    return jam::Result::ok();
}

Stdio::Output Transaction::run (const Arguments& arguments)
{
    const bool isApply { arguments.contains (Id::applyOption) };
    const bool hasExpect { arguments.contains (Id::expectOption) };
    const auto [runStatus, expectedCount] { getExpectStatus (arguments) };

    if (runStatus.failed())
        return Stdio::getFailure (runStatus);

    if (hasExpect and expectedCount != totalEditCount)
        return getExpectMismatch (getDiffDocuments (stagedFiles), expectedCount, totalEditCount);

    if (isApply)
        return runCommit();

    return runDryRun();
}

std::pair<jam::Result, int> Transaction::getExpectStatus (const Arguments& arguments)
{
    if (arguments.contains (Id::applyOption) and not arguments.contains (Id::expectOption))
        return { Stdio::fail (text::Diagnostics::failApplyRequiresExpect), 0 };

    return arguments.getInteger (Id::expectOption, 0, 0);
}

Stdio::Output Transaction::getExpectMismatch (Stdio::Documents diff, int expectedCount, int actualCount)
{
    jam::Array<jam::Result> failures;
    failures.add (Stdio::fail (text::Diagnostics::failExpectMismatch,
                               expectedCount,
                               text::Diagnostics::foundEdits,
                               actualCount,
                               text::Diagnostics::nothingWritten));
    return Stdio::getOutput (Stdio::exitMismatch, std::move (diff), std::move (failures));
}

jam::Result Transaction::getRollbackFailure (std::string_view failure, std::string_view failedPath, const jam::Result& status, const jam::Strings& unrestoredPaths)
{
    static constexpr const char* pathSeparator { ", " };
    return Stdio::fail (failure,
                        failedPath,
                        jam::Strings::getView (Id::diagnosticSeparator),
                        status,
                        text::Diagnostics::rollbackFailed,
                        jam::Strings::getView (unrestoredPaths.joinIntoString (pathSeparator)),
                        text::Diagnostics::backupKept,
                        jam::Strings::getView (UndoCache::getBlobDirectory().getFullPathName()));
}

std::tuple<jam::Result, std::string_view, jam::Strings> Transaction::applyToStagedFiles (const jam::Array<StagedFile>& stagedFiles,
                                                                                         std::string_view transactionId,
                                                                                         const jam::Array<jam::File>& folders,
                                                                                         const std::function<std::pair<jam::Result, bool> (const StagedFile&)>& function)
{
    for (int index { 0 }; index < stagedFiles.size(); ++index)
    {
        const auto& stagedFile { stagedFiles.at (index) };
        const auto [fileStatus, isChanged] { function (stagedFile) };

        if (fileStatus.failed())
        {
            const int restoreCount { isChanged ? index + 1 : index };
            jam::Strings unrestoredPaths;

            for (int restoreIndex { 0 }; restoreIndex < restoreCount; ++restoreIndex)
            {
                const auto& restoredFile { stagedFiles.at (restoreIndex) };

                if (restoredFile.restore (transactionId).failed())
                    unrestoredPaths.add (restoredFile.getDisplayPath());
            }

            removeEmptyFolders (folders);
            return { fileStatus, stagedFile.getDisplayPath(), std::move (unrestoredPaths) };
        }
    }

    return { jam::Result::ok(), std::string_view {}, jam::Strings {} };
}

Stdio::Documents Transaction::getDiffDocuments (const jam::Array<StagedFile>& stagedFiles)
{
    Stdio::Documents documents;

    for (int index { 0 }; index < stagedFiles.size(); ++index)
    {
        const auto& stagedFile { stagedFiles.at (index) };
        jam::String diffText;
        stagedFile.appendUnifiedDiff (diffText);

        if (diffText.isNotEmpty())
            documents.add (TextDocument::fromText (std::move (diffText), {}));
    }

    return documents;
}

Stdio::Output Transaction::runDryRun() const
{
    auto documents (getDiffDocuments (stagedFiles));

    if (totalEditCount == 0)
    {
        documents.add (TextDocument::fromText (Stdio::getDiagnostic (text::Diagnostics::summaryDryRunZero), {}));
        return Stdio::getOutput (Stdio::exitSuccess, std::move (documents));
    }

    documents.add (TextDocument::fromText (Stdio::getDiagnostic (text::Diagnostics::summaryDryRun,
                                                                 totalEditCount,
                                                                 text::Diagnostics::editsIn,
                                                                 stagedFiles.size(),
                                                                 text::Diagnostics::expectToWrite,
                                                                 totalEditCount,
                                                                 text::Diagnostics::toWrite), {}));
    return Stdio::getOutput (Stdio::exitSuccess, std::move (documents));
}

Stdio::Output Transaction::runCommit()
{
    if (totalEditCount == 0)
        return Stdio::getOutput (Stdio::exitSuccess, Stdio::getDocuments (Stdio::getDiagnostic (text::Diagnostics::summaryAppliedZero)));

    if (stagedFiles.isEmpty())
        return Stdio::getOutput (Stdio::exitSuccess, Stdio::getDocuments (Stdio::getDiagnostic (text::Diagnostics::summaryNoContentChanged)));

    const auto [commitStatus, txId] { commit() };

    if (commitStatus.failed() and txId.isEmpty())
        return Stdio::getFailure (commitStatus);

    auto appliedSummary (Stdio::getDocuments (Stdio::getDiagnostic (text::Diagnostics::summaryApplied,
                                                                    totalEditCount,
                                                                    text::Diagnostics::editsIn,
                                                                    stagedFiles.size(),
                                                                    text::Diagnostics::transactionOpen,
                                                                    txId,
                                                                    Chars::closeParen)));

    if (commitStatus.failed())
    {
        jam::Array<jam::Result> failures;
        failures.add (commitStatus);
        return Stdio::getOutput (Stdio::exitError, std::move (appliedSummary), std::move (failures));
    }

    return Stdio::getOutput (Stdio::exitSuccess, std::move (appliedSummary));
}

static jam::Result createFolders (const jam::Array<jam::File>& folders, std::string_view transactionId)
{
    int createdCount { 0 };

    while (createdCount < folders.size() and folders.at (createdCount).createDirectory().wasOk())
        ++createdCount;

    if (createdCount == folders.size())
        return jam::Result::ok();

    Transaction::removeEmptyFolders (folders);
    UndoCache::removeTransaction (transactionId);
    return Writer::getWriteFailure (jam::Strings::getView (folders.at (createdCount).getFullPathName()), text::Diagnostics::failOverwriteFailed);
}

static std::pair<jam::Result, jam::String> getCommitFailure (std::string_view transactionId, const jam::Result& commitStatus, std::string_view failedPath, const jam::Strings& unrestoredPaths)
{
    if (unrestoredPaths.size() == 0)
    {
        UndoCache::removeTransaction (transactionId);
        return { Writer::getWriteFailure (failedPath, jam::Strings::getView (commitStatus.getErrorMessage())), {} };
    }

    return { Transaction::getRollbackFailure (text::Diagnostics::failWrite, failedPath, commitStatus, unrestoredPaths), {} };
}

std::pair<jam::Result, jam::String> Transaction::commit()
{
    const auto folders (getMissingFolders());
    const auto [stageStatus, txId] { UndoCache::addTransaction (commandName, stagedFiles, folders) };

    if (stageStatus.failed())
        return { stageStatus, {} };

    const auto folderStatus { createFolders (folders, txId) };

    if (folderStatus.failed())
        return { folderStatus, {} };

    const auto [commitStatus, failedPath, unrestoredPaths] { applyToStagedFiles (stagedFiles, txId, folders, [&transactionId = txId] (const StagedFile& stagedFile)
    {
        return stagedFile.commit (transactionId);
    }) };

    if (commitStatus.failed())
        return getCommitFailure (txId, commitStatus, failedPath, unrestoredPaths);

    const auto publishStatus { UndoCache::publishTransaction (txId) };
    UndoCache::removeOldestTransactions();
    return { publishStatus, txId };
}

static void addMissingFolders (jam::Array<jam::File>& folders, const jam::File& targetFile)
{
    jam::File folder { targetFile.getParentDirectory() };

    while (not folder.exists() and not folders.contains (folder))
    {
        folders.add (folder);
        folder = folder.getParentDirectory();
    }
}

jam::Array<jam::File> Transaction::getMissingFolders() const
{
    jam::Array<jam::File> folders;

    for (int index { 0 }; index < stagedFiles.size(); ++index)
    {
        const auto& stagedFile { stagedFiles.at (index) };

        if (not stagedFile.isExisting())
            addMissingFolders (folders, stagedFile.getTargetFile());
    }

    std::sort (folders.begin(), folders.end());
    return folders;
}

void Transaction::removeEmptyFolders (const jam::Array<jam::File>& folders)
{
    for (int index { folders.size() - 1 }; index >= 0; --index)
        jam::ignoreUnused (folders.at (index).deleteFile());
}
