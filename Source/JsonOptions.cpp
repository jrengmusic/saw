#include "JsonOptions.h"
#include "Stdio.h"
#include "generated/Generated.h"

static std::pair<jam::Result, int> getIndentValue (const Arguments& arguments)
{
    const auto [integerStatus, indentValue] { arguments.getInteger (Id::jsonIndentOption, 0, JsonOptions::defaultIndent) };

    if (integerStatus.failed())
        return { integerStatus, JsonOptions::defaultIndent };

    if (indentValue > JsonOptions::maximumIndent)
        return { Stdio::fail (text::Diagnostics::failJsonIndentRange, JsonOptions::maximumIndent), JsonOptions::defaultIndent };

    return { jam::Result::ok(), indentValue };
}

static std::pair<jam::Result, int> getCountValue (const Arguments& arguments, std::string_view option, int defaultValue)
{
    return arguments.getInteger (option, 0, defaultValue);
}

static jam::Result getFirstFailure (const jam::Result& argumentsStatus,
                                    const jam::Result& indentStatus,
                                    const jam::Result& skipStatus,
                                    const jam::Result& takeStatus)
{
    if (argumentsStatus.failed())
        return argumentsStatus;

    if (indentStatus.failed())
        return indentStatus;

    if (skipStatus.failed())
        return skipStatus;

    return takeStatus;
}

static jam::Array<std::string_view> getModePositionals (const Arguments& arguments, std::string_view modeOption)
{
    jam::Array<std::string_view> values;
    const auto& positionals { arguments.getPositionals() };

    for (int index { 1 }; index < positionals.size(); ++index)
        if (Arguments::matchesOption (arguments.getPositionalMode (index), modeOption))
            values.add (positionals.at (index));

    return values;
}

static jam::Array<std::string_view> getInputFiles (const Arguments& arguments)
{
    jam::Array<std::string_view> files;
    const auto& positionals { arguments.getPositionals() };

    for (int index { 1 }; index < positionals.size(); ++index)
        if (arguments.getPositionalMode (index).empty())
            files.add (positionals.at (index));

    return files;
}

static std::string_view getFilterArgument (const Arguments& arguments)
{
    if (not arguments.getPositionals().isEmpty())
        return arguments.getPositionals().at (0);

    return {};
}

JsonOptions::JsonOptions (const Arguments& arguments)
    : JsonOptions { arguments,
                    getIndentValue (arguments),
                    getCountValue (arguments, Id::jsonSkipOption, 0),
                    getCountValue (arguments, Id::jsonTakeOption, Arguments::openRangeEnd) }
{
}

JsonOptions::JsonOptions (const Arguments& arguments,
                          std::pair<jam::Result, int> indentParsed,
                          std::pair<jam::Result, int> skipParsed,
                          std::pair<jam::Result, int> takeParsed)
    : isNullInput { arguments.contains (Id::jsonNullInputOption) }
    , isRawInput { arguments.contains (Id::jsonRawInputOption) }
    , isSlurp { arguments.contains (Id::jsonSlurpOption) }
    , isCompact { arguments.contains (Id::jsonCompactOption) }
    , isRawOutput { arguments.contains (Id::jsonRawOutputOption) or arguments.contains (Id::jsonRawOutput0Option) or arguments.contains (Id::jsonJoinOutputOption) }
    , isRawOutput0 { arguments.contains (Id::jsonRawOutput0Option) }
    , isJoinOutput { arguments.contains (Id::jsonJoinOutputOption) }
    , isAscii { arguments.contains (Id::jsonAsciiOption) }
    , isSortedKeys { arguments.contains (Id::jsonSortKeysOption) }
    , isColourRequested { arguments.contains (Id::jsonColourOption) }
    , isMonochrome { arguments.contains (Id::jsonMonochromeOption) }
    , isTab { arguments.contains (Id::jsonTabOption) }
    , indent { indentParsed.second }
    , isStream { arguments.contains (Id::jsonStreamOption) or arguments.contains (Id::jsonStreamErrorsOption) }
    , isStreamErrors { arguments.contains (Id::jsonStreamErrorsOption) }
    , isSeq { arguments.contains (Id::jsonSeqOption) }
    , isFromFile { arguments.contains (Id::jsonFromFileOption) }
    , isExitStatus { arguments.contains (Id::jsonExitStatusOption) }
    , isVersion { arguments.contains (Id::versionOption) }
    , isBuildConfiguration { arguments.contains (Id::jsonBuildConfigurationOption) }
    , isRunTests { arguments.contains (Id::jsonRunTestsOption) }
    , skipCount { skipParsed.second }
    , takeCount { takeParsed.second }
    , filterArgument { getFilterArgument (arguments) }
    , inputFiles { getInputFiles (arguments) }
    , stringArguments { getModePositionals (arguments, Id::jsonArgsOption) }
    , jsonArguments { getModePositionals (arguments, Id::jsonJsonArgsOption) }
    , libraryPaths { arguments.getValues (Id::jsonLibraryPathOption) }
    , argNamedValues { arguments.getValues (Id::jsonArgNamedOption) }
    , argJsonNamedValues { arguments.getValues (Id::jsonArgJsonOption) }
    , slurpFileNamedValues { arguments.getValues (Id::jsonSlurpFileOption) }
    , rawFileNamedValues { arguments.getValues (Id::jsonRawFileOption) }
    , status { getFirstFailure (arguments.getStatus(), indentParsed.first, skipParsed.first, takeParsed.first) }
{
}

const jam::Result& JsonOptions::getStatus() const noexcept
{
    return status;
}
