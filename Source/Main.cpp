/** @file Main.cpp
 *  @brief The program entry point. `--mcp` starts the tool server, `page --follow` starts PageFollow, and any other argument list runs one command line.
 */
#include <jam.h>
#include "Arguments.h"
#include "CommandLine.h"
#include "Stdio.h"
#include "PageFollow.h"
#include "ToolServer.h"
#include "generated/Generated.h"
#if JAM_WINDOWS
#include <windows.h>
#include <shellapi.h>
#endif

#if JAM_WINDOWS
static jam::Strings getCommandLineArguments()
{
    jam::Strings arguments;
    int argumentCount { 0 };
    const std::unique_ptr<LPWSTR, decltype (&LocalFree)> wideArguments { CommandLineToArgvW (GetCommandLineW(), &argumentCount), &LocalFree };
    EXPECT (wideArguments != nullptr);

    for (int index { 1 }; index < argumentCount; ++index)
        arguments.add (jam::Codec::Utf16::fromWideString (wideArguments.get()[index]));

    return arguments;
}
#endif

static bool isMcp (jam::Span<const std::string_view> arguments)
{
    return static_cast<int> (arguments.size()) == Arguments::firstOptionIndex and Arguments::matchesOption (arguments[0], Id::mcpOption);
}

static std::unique_ptr<jam::ApplicationBase> createToolServer()
{
    return std::make_unique<ToolServer>();
}

static int runToolServer (const char* programPath)
{
    const char* toolArguments[] { programPath };

    jam::ApplicationBase::createInstance = &createToolServer;
    return jam::ApplicationBase::main (static_cast<int> (std::size (toolArguments)), toolArguments);
}

static std::unique_ptr<jam::ApplicationBase> createPageFollow()
{
    return std::make_unique<PageFollow>();
}

static int runPageFollow (int argc, char* argv[])
{
    jam::Array<const char*> programArguments;
    programArguments.ensureStorageAllocated (argc);

    for (int index { 0 }; index < argc; ++index)
        programArguments.add (argv[index]);

    jam::ApplicationBase::createInstance = &createPageFollow;
    return jam::ApplicationBase::main (argc, programArguments.data());
}

int main (int argc, char* argv[])
{
#if JAM_WINDOWS
    SetConsoleOutputCP (CP_UTF8);
    jam::ignoreUnused (argc);

    const auto ownedArguments (getCommandLineArguments());
    jam::Array<std::string_view> arguments;
    arguments.ensureStorageAllocated (ownedArguments.size());

    for (int index { 0 }; index < ownedArguments.size(); ++index)
        arguments.add (ownedArguments.getView (index));
#else
    jam::Array<std::string_view> arguments;
    arguments.ensureStorageAllocated (argc - 1);

    for (int index { 1 }; index < argc; ++index)
        arguments.add (std::string_view { argv[index] });
#endif

    const jam::Span<const std::string_view> argumentSpan { arguments.data(), static_cast<size_t> (arguments.size()) };

    if (isMcp (argumentSpan))
        return runToolServer (argv[0]);

    if (PageFollow::isRequested (argumentSpan))
        return runPageFollow (argc, argv);

    return Stdio::write (CommandLine::run (argumentSpan, Input::Source { Input::StandardInput {} }));
}
