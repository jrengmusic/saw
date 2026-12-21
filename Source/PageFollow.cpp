#include "PageFollow.h"
#include "Page.h"
#include "Paths.h"
#include "generated/Generated.h"

static constexpr size_t singleFilePositionalCount { 1 };

static std::pair<jam::Result, jam::File> getFollowTarget (const Arguments& arguments)
{
    const auto positionals (arguments.getPositionals (0));
    const bool isSingleFile { positionals.size() == singleFilePositionalCount and positionals.front().compare (Id::stdinArgument) != 0 };

    if (isSingleFile)
        return { jam::Result::ok(), Paths::getLinkedTarget (positionals.front()) };

    const std::string_view followOptionName { Arguments::getOptionName (arguments.getLastFlag ({ Id::followOption, Id::followNameOption })) };
    return { Stdio::fail (text::Diagnostics::failFollowUnavailable, followOptionName), jam::File {} };
}

bool PageFollow::isRequested (jam::Span<const std::string_view> arguments)
{
    if (arguments.empty())
        return false;

    const bool isPageVerb { jam::Strings::getView (Id::page.toString()).compare (arguments.front()) == 0 };
    const auto pageArguments { Page::getArguments (arguments) };
    return isPageVerb and (pageArguments.contains (Id::followOption) or pageArguments.contains (Id::followNameOption));
}

const jam::String PageFollow::getApplicationName()
{
    return ProjectInfo::projectName;
}

const jam::String PageFollow::getApplicationVersion()
{
    return ProjectInfo::versionString;
}

bool PageFollow::moreThanOneInstanceAllowed()
{
    return true;
}

void PageFollow::initialise (const jam::String&)
{
    const auto commandLineStorage (jam::ApplicationBase::getCommandLineParameterArray());
    jam::Array<std::string_view> views;

    for (int index { 0 }; index < commandLineStorage.size(); ++index)
        views.add (commandLineStorage.getView (index));

    const Arguments arguments { Page::getArguments (jam::Span<const std::string_view> { views.data(), static_cast<size_t> (views.size()) }) };
    const auto [targetResult, targetFile] { getFollowTarget (arguments) };

    if (targetResult.failed())
        writeOutput (Stdio::getFailure (targetResult));
    else
        startFollowing (arguments, targetFile);
}

void PageFollow::shutdown()
{
    watcher.removeListener (this);
}

void PageFollow::anotherInstanceStarted (const jam::String&)
{
}

void PageFollow::systemRequestedQuit()
{
    quit();
}

void PageFollow::suspended()
{
}

void PageFollow::resumed()
{
}

void PageFollow::unhandledException (const std::exception*, const jam::String&, int)
{
}

void PageFollow::startFollowing (const Arguments& arguments, const jam::File& file)
{
    target = file;
    isFollowingName = arguments.contains (Id::followNameOption);
    remainingBytes = arguments.contains (Id::noLimitOption) ? std::numeric_limits<size_t>::max() : Stdio::outputLimitBytes;

    if (writeOutput (Page::run (arguments, Input::Source { Input::StandardInput {} })))
    {
        stream = std::make_unique<jam::FileInputStream> (target);

        if (stream->openedOk())
        {
            offset = stream->getTotalLength();
            watcher.addFolder (target.getParentDirectory());
            watcher.addListener (this);
        }
        else
        {
            writeOutput (Stdio::getFailure (stream->getStatus()));
        }
    }
}

void PageFollow::fileChanged (const jam::File& file, jam::FileWatcher::Event event)
{
    if (file == target)
    {
        const bool isReopening { isFollowingName and (event == jam::FileWatcher::Event::fileCreated or event == jam::FileWatcher::Event::fileRenamedNewName) };

        if (not isReopening or reopen())
        {
            if ((isReopening or event == jam::FileWatcher::Event::fileUpdated) and stream != nullptr and stream->openedOk())
                writeAppended();
        }
    }
}

bool PageFollow::reopen()
{
    stream = std::make_unique<jam::FileInputStream> (target);
    offset = 0;

    if (not stream->openedOk())
    {
        writeOutput (Stdio::getFailure (stream->getStatus()));
        return false;
    }

    return true;
}

void PageFollow::writeAppended()
{
    if (isFollowingName and stream->getTotalLength() < offset)
        offset = 0;

    if (stream->getTotalLength() > offset)
        writeOutput (Stdio::getOutput (Stdio::exitSuccess, Stdio::getDocuments (readAppendedBytes())));
}

jam::String PageFollow::readAppendedBytes()
{
    static constexpr size_t maximumChunkSize { static_cast<size_t> (std::numeric_limits<int>::max()) };
    const int64_t remainingLength { stream->getTotalLength() - offset };

    if (remainingLength <= 0)
        return jam::String {};

    const size_t expectedSize { static_cast<size_t> (remainingLength) };
    jam::String bytes;
    bytes.resize (expectedSize);
    stream->setPosition (offset);
    size_t totalRead { 0 };

    while (totalRead < expectedSize)
    {
        const int chunkSize { static_cast<int> (jam::Utilities::findMinimum (expectedSize - totalRead, maximumChunkSize)) };
        const int count { stream->read (bytes.rawData() + totalRead, chunkSize) };

        if (count <= 0)
            break;

        totalRead += static_cast<size_t> (count);
    }

    bytes.resize (totalRead);
    offset += static_cast<int64_t> (totalRead);
    return bytes;
}

bool PageFollow::writeOutput (Stdio::Output output)
{
    const auto [limitedOutput, bytesLeft, lines, omittedLines] { Stdio::getLimitedOutput (std::move (output), remainingBytes, printedLines) };
    remainingBytes = bytesLeft;
    printedLines = lines;
    const int exitCode { Stdio::write (limitedOutput) };
    const bool isFinished { exitCode != Stdio::exitSuccess or omittedLines > 0 };

    if (isFinished)
    {
        watcher.removeListener (this);
        jam::ApplicationBase::setApplicationReturnValue (exitCode);
        quit();
    }

    return not isFinished;
}
