#include "PageConfiguration.h"
#include "PageOptions.h"
#include "Input.h"
#include "Paths.h"
#include "TextDocument.h"
#include "generated/Generated.h"

static constexpr size_t quotePairLength { 2 };
static constexpr size_t singleLength { 1 };
static constexpr int firstLine { 1 };

static jam::String getEnvironment (std::string_view name)
{
    return jam::String { juce::SystemStats::getEnvironmentVariable (jam::String { name }.toJuceString(), {}) };
}

static juce::File getHomeConfigDirectory()
{
    return juce::File::getSpecialLocation (juce::File::userHomeDirectory)
        .getChildFile (jam::String { Id::homeConfigFolderName }.toJuceString())
        .getChildFile (jam::String { Id::batFolderName }.toJuceString());
}

static juce::File getConfigDirectoryFromEnvironment()
{
    const auto directoryText { getEnvironment (Id::batConfigDirectoryVariable) };
    const auto xdgConfigHome { getEnvironment (Id::xdgConfigHomeVariable) };

    if (directoryText.isNotEmpty())
        return juce::File { directoryText.toJuceString() };

    if (xdgConfigHome.isNotEmpty())
        return juce::File { xdgConfigHome.toJuceString() }.getChildFile (jam::String { Id::batFolderName }.toJuceString());

    return getHomeConfigDirectory();
}

static juce::File getConfigFileFromEnvironment (const juce::File& configDirectory)
{
    if (std::getenv (Id::batConfigPathVariable.data()) != nullptr)
        return juce::File { getEnvironment (Id::batConfigPathVariable).toJuceString() };

    return configDirectory.getChildFile (Id::config.toString().toJuceString());
}

static bool isQuotedValue (std::string_view value)
{
    static constexpr char doubleQuote { '"' };
    static constexpr char singleQuote { '\'' };
    return value.size() >= quotePairLength and (value.front() == doubleQuote or value.front() == singleQuote) and value.back() == value.front();
}

static std::string_view getOptionValue (std::string_view optionText)
{
    static constexpr char optionValueSign { '=' };
    static constexpr size_t noNameLength { 0 };
    const auto separator { jam::simd::findByte (optionText.data(), optionText.size(), 0, optionValueSign) };
    const size_t valueStart { separator < optionText.size() ? separator + singleLength : noNameLength };
    return optionText.substr (valueStart);
}

static jam::String getUnquoted (std::string_view optionText)
{
    const auto value { getOptionValue (optionText) };
    const size_t valueStart { optionText.size() - value.size() };
    jassert (isQuotedValue (value));
    jam::String unquoted;
    jam::String::appendBytes (unquoted, optionText.substr (0, valueStart));
    jam::String::appendBytes (unquoted, value.substr (singleLength, value.size() - quotePairLength));
    return unquoted;
}

static void addOptionTextsOf (jam::Strings& optionTexts, const jam::Strings& strings)
{
    for (int index { 0 }; index < strings.size(); ++index)
    {
        const auto optionText { strings.getView (index) };

        if (isQuotedValue (getOptionValue (optionText)))
            optionTexts.add (getUnquoted (optionText));
        else
            optionTexts.add (optionText);
    }
}

static std::string_view getTrimmedLine (std::string_view text) noexcept
{
    size_t start { 0 };
    size_t end { text.size() };

    while (start < end and jam::Document::isWhitespace (static_cast<unsigned char> (text.at (start))))
        ++start;

    while (end > start and jam::Document::isWhitespace (static_cast<unsigned char> (text.at (end - 1))))
        --end;

    return text.substr (start, end - start);
}

template <typename Function>
static void applyToFileOptions (std::string_view configText, const Function& function)
{
    static constexpr char commentChar { '#' };

    TextDocument::applyToLines (configText, juce::Range<int> { firstLine, Arguments::openRangeEnd }, [&function] (int, std::string_view line)
    {
        const auto trimmed { getTrimmedLine (line) };

        if (not trimmed.empty() and trimmed.front() != commentChar)
            function (trimmed);

        return true;
    });
}

static void addFileOptionTexts (jam::Strings& optionTexts, std::string_view configText)
{
    applyToFileOptions (configText, [&optionTexts] (std::string_view trimmed)
    {
        if (isQuotedValue (getOptionValue (trimmed)))
            optionTexts.add (getUnquoted (trimmed));
    });
}

static jam::String getOptionPair (std::string_view optionName, std::string_view valueText)
{
    jam::String optionText;
    jam::String::appendBytes (optionText, optionName);
    jam::String::appendByte (optionText, static_cast<char> (Chars::equals));
    jam::String::appendBytes (optionText, valueText);
    return optionText;
}

static void addEnvironmentVariableTexts (jam::Strings& optionTexts)
{
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 7> environmentOptions {{
        { Id::batThemeVariable, Id::themeOption },
        { Id::batThemeLightVariable, Id::themeLightOption },
        { Id::batThemeDarkVariable, Id::themeDarkOption },
        { Id::batStyleVariable, Id::styleOption },
        { Id::batPagerVariable, Id::pagerOption },
        { Id::batPagingVariable, Id::pagingOption },
        { Id::batWidthVariable, Id::terminalWidthOption }
    }};

    for (const auto& [variableName, optionName] : environmentOptions)
    {
        const auto valueText { getEnvironment (variableName) };

        if (valueText.isNotEmpty())
            optionTexts.add (getOptionPair (optionName, valueText));
    }
}

static jam::Strings getOptionTexts (std::string_view configText)
{
    jam::Strings optionTexts;
    addFileOptionTexts (optionTexts, configText);
    addEnvironmentVariableTexts (optionTexts);
    addOptionTextsOf (optionTexts, jam::Strings::fromTokens (getEnvironment (Id::batOptionsVariable), Id::wordBreakCharacters.data(), Chars::quotes));
    return optionTexts;
}

static jam::Array<std::string_view> getArgumentList (std::string_view configText, const jam::Strings& optionTexts)
{
    jam::Array<std::string_view> argumentList;
    argumentList.add (jam::Strings::getView (Id::page.toString()));
    int ownedIndex { 0 };

    applyToFileOptions (configText, [&argumentList, &optionTexts, &ownedIndex] (std::string_view trimmed)
    {
        if (isQuotedValue (getOptionValue (trimmed)))
        {
            argumentList.add (optionTexts.getView (ownedIndex));
            ++ownedIndex;
        }
        else
            argumentList.add (trimmed);
    });

    for (int index { ownedIndex }; index < optionTexts.size(); ++index)
        argumentList.add (optionTexts.getView (index));

    return argumentList;
}
juce::File PageConfiguration::getPageLibraryFile()
{
#if JUCE_WINDOWS
    return Paths::getCarriedFile (files::pageLibraryName, files::pageLibraryWindows);
#else
    return Paths::getCarriedFile (files::pageLibraryName, files::pageLibrary);
#endif
}

static juce::File getPageLibraryFolder()
{
    const auto pageLibraryFile { PageConfiguration::getPageLibraryFile() };

    if (pageLibraryFile.existsAsFile())
        return pageLibraryFile.getParentDirectory();

    return juce::File {};
}

static jam::String getStyleSheetFileName (std::string_view themeName)
{
    jam::String fileName;
    jam::String::appendBytes (fileName, themeName);
    jam::String::appendBytes (fileName, files::styleSheetExtension);
    return fileName;
}

static juce::String getStyleSheetPattern()
{
    jam::String pattern;
    jam::String::appendBytes (pattern, Id::styleSheetWildcard);
    jam::String::appendBytes (pattern, files::styleSheetExtension);
    return pattern.toJuceString();
}

static std::unique_ptr<Input> getStyleSheetText (const juce::File& folder, std::string_view themeName)
{
    const auto fileName { getStyleSheetFileName (themeName) };
    const auto styleSheetFile { folder.getChildFile (fileName.toJuceString()) };
    return Input::fromFile (styleSheetFile, Input::allBytes);
}

static bool isNonTheme (std::string_view baseName)
{
    static const std::array nonThemeNames { jam::Strings::getView (Id::style.toString()), files::pageLibraryName };

    for (const auto nonThemeName : nonThemeNames)
        if (nonThemeName.compare (baseName) == 0) return true;

    return false;
}

static void addThemeNames (jam::Strings& themeNames, const juce::File& folder)
{
    for (const auto& styleSheetFile : folder.findChildFiles (juce::File::findFiles, false, getStyleSheetPattern()))
    {
        const auto themeName { styleSheetFile.getFileNameWithoutExtension() };

        if (not isNonTheme (jam::Strings::getView (themeName)))
            themeNames.add (jam::String { themeName });
    }
}

static std::string_view getConfigText (const std::unique_ptr<Input>& configInput)
{
    if (configInput != nullptr)
        return configInput->getBytes();

    return {};
}

PageConfiguration::PageConfiguration()
    : configDirectory { getConfigDirectoryFromEnvironment() },
      configFile { getConfigFileFromEnvironment (configDirectory) },
      configInput { Input::fromFile (configFile, Input::allBytes) },
      optionTexts { getOptionTexts (getConfigText (configInput)) },
      argumentList { getArgumentList (getConfigText (configInput), optionTexts) },
      arguments { PageOptions::getArguments (argumentList) }
{
}

const Arguments& PageConfiguration::getArguments() const noexcept
{
    return arguments;
}

juce::File PageConfiguration::getConfigFile() const
{
    return configFile;
}

juce::File PageConfiguration::getConfigDirectory() const
{
    return configDirectory;
}

juce::File PageConfiguration::getThemeFolder() const
{
    return configDirectory.getChildFile (jam::String { Id::themeFolderName }.toJuceString());
}

std::unique_ptr<Input> PageConfiguration::getStyleSheet (std::string_view themeName) const
{
    auto themeStyleSheet { getStyleSheetText (getThemeFolder(), themeName) };

    if (themeStyleSheet != nullptr)
        return themeStyleSheet;

    return getStyleSheetText (getPageLibraryFolder(), themeName);
}

jam::String PageConfiguration::getThemeText() const
{
    static constexpr char newlineChar { static_cast<char> (Chars::newline) };
    jam::Strings themeNames;
    addThemeNames (themeNames, getThemeFolder());
    addThemeNames (themeNames, getPageLibraryFolder());
    themeNames.sort (false);
    themeNames.removeDuplicates (false);

    jam::String text;

    for (int index { 0 }; index < themeNames.size(); ++index)
    {
        jam::String::appendBytes (text, themeNames.getView (index));
        jam::String::appendByte (text, newlineChar);
    }

    return text;
}
