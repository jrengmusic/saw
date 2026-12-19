#include "Writer.h"
#include "Stdio.h"
#include "generated/Generated.h"

static jam::Result setMetadata (const jam::File& file, const jam::File& source)
{
    if (jam::File::setMetadata (file, source))
        return jam::Result::ok();

    return Stdio::fail (text::Diagnostics::failOverwriteFailed);
}

static jam::Result setBytes (const jam::File& file, const std::function<bool (jam::OutputStream&)>& writeBytes)
{
    jam::FileOutputStream stream { file };

    if (not stream.openedOk())
        return Stdio::fail (text::Diagnostics::failOverwriteFailed);

    const bool isWritten { writeBytes (stream) };
    stream.flush();

    if (stream.getStatus().failed())
        return stream.getStatus();

    if (not isWritten or file.getSize() != stream.getPosition())
        return Stdio::fail (text::Diagnostics::failOverwriteFailed);

    return jam::Result::ok();
}

static jam::Result setPlannedFile (const jam::File& file, const jam::File& targetFile, std::string_view bytes)
{
    const auto writeStatus { Writer::toNewFile (file, bytes) };

    if (writeStatus.failed())
        return writeStatus;

    return setMetadata (file, targetFile);
}

jam::Result Writer::toNewFile (const jam::File& newFile, std::string_view bytes)
{
    EXPECT (newFile.getSize() == 0);
    return setBytes (newFile, [bytes] (jam::OutputStream& stream)
    {
        static constexpr size_t maximumChunkSize { std::numeric_limits<int>::max() };
        auto remaining { bytes };

        while (not remaining.empty())
        {
            const auto chunk { remaining.substr (0, maximumChunkSize) };

            if (not stream.write (chunk.data(), chunk.size()))
                return false;

            remaining.remove_prefix (chunk.size());
        }

        return true;
    });
}

jam::Result Writer::toNewFile (const jam::File& newFile, const std::function<bool (jam::OutputStream&)>& writeBytes)
{
    EXPECT (newFile.getSize() == 0);
    return setBytes (newFile, writeBytes);
}

jam::Result Writer::toFile (const jam::File& targetFile, std::string_view bytes)
{
    const jam::TemporaryFile temp { targetFile, jam::TemporaryFile::OptionFlags::useHiddenFile };
    const auto writeStatus { toNewFile (temp.getFile(), bytes) };

    if (writeStatus.failed())
        return writeStatus;

    if (targetFile.existsAsFile())
    {
        const auto metadataStatus { setMetadata (temp.getFile(), targetFile) };

        if (metadataStatus.failed())
            return metadataStatus;
    }

    if (not jam::File::replaceFileIn (temp.getFile(), targetFile))
        return Stdio::fail (text::Diagnostics::failOverwriteFailed);

    return jam::Result::ok();
}

jam::Result Writer::toStagedFile (const jam::File& stagedFile, const jam::File& targetFile, std::string_view bytes)
{
    if (jam::File::hasSameGroup (stagedFile.getParentDirectory(), targetFile.getParentDirectory()))
        return setPlannedFile (stagedFile, targetFile, bytes);

    const jam::TemporaryFile temp { targetFile, jam::TemporaryFile::OptionFlags::useHiddenFile };
    const auto writeStatus { setPlannedFile (temp.getFile(), targetFile, bytes) };

    if (writeStatus.failed())
        return writeStatus;

    if (not jam::File::moveFileTo (temp.getFile(), stagedFile))
        return Stdio::fail (text::Diagnostics::failOverwriteFailed);

    return jam::Result::ok();
}

jam::Result Writer::getWriteFailure (std::string_view displayPath, std::string_view reason)
{
    return Stdio::fail (text::Diagnostics::failWrite,
                        displayPath,
                        jam::Strings::getView (Id::diagnosticSeparator),
                        reason,
                        text::Diagnostics::rolledBack);
}

jam::Result Writer::getWriteStatus (const jam::File& file, std::string_view displayPath)
{
    if (file.existsAsFile())
    {
        std::error_code linkError;
        const auto numLinks { std::filesystem::hard_link_count (std::filesystem::u8path (jam::Strings::getView (file.getFullPathName())), linkError) };

        if (linkError.value() != 0)
            return Stdio::fail (text::Diagnostics::failRead, displayPath);

        if (numLinks > 1)
            return Stdio::fail (text::Diagnostics::failHardLinkedFile, displayPath);

        if (not file.hasWriteAccess())
            return Stdio::fail (text::Diagnostics::failReadOnlyFile, displayPath);

        if (file.getParentDirectory().hasWriteAccess() and not jam::File::hasDeleteAccess (file))
            return getWriteFailure (displayPath, text::Diagnostics::failOverwriteFailed);
    }

    return jam::Result::ok();
}
