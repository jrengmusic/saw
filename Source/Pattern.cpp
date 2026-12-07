#include "Pattern.h"
#include "Stdio.h"
#include "generated/Generated.h"

static char getLowerCaseAscii (char byte) noexcept
{
    if (byte >= static_cast<char> (Chars::upperA) and byte <= static_cast<char> (Chars::upperZ)) return static_cast<char> (byte + (Chars::lowerA - Chars::upperA));

    return byte;
}

static char getUpperCaseAscii (char byte) noexcept
{
    if (byte >= static_cast<char> (Chars::lowerA) and byte <= static_cast<char> (Chars::lowerZ)) return static_cast<char> (byte - (Chars::lowerA - Chars::upperA));

    return byte;
}

static bool isWordByte (char byte) noexcept
{
    return jam::Document::isLetter (static_cast<unsigned char> (byte)) or jam::Document::isDigit (static_cast<unsigned char> (byte)) or byte == static_cast<char> (Chars::underscore);
}

static jam::String getFoldedText (std::string_view sourceText, bool isIgnoreCase)
{
    jam::String folded { sourceText };
    if (isIgnoreCase) std::transform (folded.rawData(), std::next (folded.rawData(), static_cast<std::ptrdiff_t> (folded.size())), folded.rawData(), getLowerCaseAscii);
    return folded;
}

static jam::String getEscapedLiteralRegex (std::string_view literal, bool isIgnoreCase)
{
    jam::String regex;

    for (const char byte : literal)
    {
        if (isIgnoreCase and jam::Document::isLetter (static_cast<unsigned char> (byte)))
        {
            const char lowerByte { getLowerCaseAscii (byte) };
            jam::Codec::Utf8::appendEncoded (regex, Chars::openBracket);
            jam::Codec::Utf8::appendEncoded (regex, lowerByte);
            jam::Codec::Utf8::appendEncoded (regex, getUpperCaseAscii (lowerByte));
            jam::Codec::Utf8::appendEncoded (regex, Chars::closeBracket);
        }
        else
        {
            jam::RegExp::appendEscaped (regex, byte);
        }
    }

    return regex;
}

static size_t getMatchOffset (std::string_view line, std::string_view match) noexcept
{
    return static_cast<size_t> (match.data() - line.data());
}

static bool isWordAdjacent (std::string_view line, std::string_view match) noexcept
{
    const size_t start { getMatchOffset (line, match) };
    const size_t end { start + match.size() };
    return (start > 0 and isWordByte (line.at (start - 1))) or (end < line.size() and isWordByte (line.at (end)));
}

static juce::Result getTextsValidity (juce::Span<const std::string_view> patternTexts)
{
    for (const std::string_view patternText : patternTexts)
    {
        if (patternText.empty()) return Stdio::fail (text::Diagnostics::failPatternEmpty);

        if (patternText.find (static_cast<char> (Chars::newline)) != std::string_view::npos) return Stdio::fail (text::Diagnostics::failPatternNewline);
    }

    return juce::Result::ok();
}

static jam::String getRegexSource (juce::Span<const std::string_view> patternTexts, bool isRegex, bool isIgnoreCase)
{
    if (patternTexts.size() == 1) return jam::String { patternTexts.front() };

    jam::String source;

    for (size_t index { 0 }; index < patternTexts.size(); ++index)
    {
        const std::string_view patternText { patternTexts[index] };

        if (index > 0) jam::Codec::Utf8::appendEncoded (source, Chars::pipe);

        jam::String::appendBytes (source, Id::groupRegexPrefix);
        const jam::String escaped { isRegex ? jam::String {} : getEscapedLiteralRegex (patternText, isIgnoreCase) };
        jam::String::appendBytes (source, isRegex ? patternText : std::string_view { escaped });
        jam::Codec::Utf8::appendEncoded (source, Chars::closeParen);
    }

    return source;
}

static jam::String getJoinedTexts (juce::Span<const std::string_view> patternTexts)
{
    jam::String joined;

    for (size_t index { 0 }; index < patternTexts.size(); ++index)
    {
        if (index > 0) jam::Codec::Utf8::appendEncoded (joined, Chars::pipe);

        jam::String::appendBytes (joined, patternTexts[index]);
    }

    return joined;
}

static jam::Strings getPrefilterLiterals (juce::Span<const std::string_view> patternTexts, bool isIgnoreCase)
{
    jam::Strings literals;

    for (const std::string_view patternText : patternTexts)
        literals.add (getFoldedText (patternText, isIgnoreCase));

    return literals;
}

static jam::Strings getPrefilterLiterals (const jam::String& compiledPattern, const jam::RegExp& regExp, bool isIgnoreCase)
{
    if (jam::Codec::Utf8::isValid (compiledPattern))
        return regExp.getRequiredLiterals (isIgnoreCase);

    return {};
}

static std::unique_ptr<jam::LiteralSet> getLiteralSet (jam::Strings literals, bool isIgnoreCase)
{
    if (literals.isEmpty()) return nullptr;

    return jam::LiteralSet::create (std::move (literals), isIgnoreCase);
}

static jam::String getCompiledRegexPattern (const jam::String& rawPattern,
                                            bool isIgnoreCase,
                                            bool isExactLine,
                                            bool isWord)
{
    jam::String compiled;

    if (isExactLine)
    {
        jam::String::appendBytes (compiled, isIgnoreCase ? Id::exactIgnoreCaseRegexPrefix : Id::exactRegexPrefix);
        jam::String::appendBytes (compiled, rawPattern);
        jam::String::appendBytes (compiled, Id::exactRegexSuffix);
    }
    else if (isIgnoreCase)
    {
        jam::String::appendBytes (compiled, Id::ignoreCaseRegexPrefix);
        jam::String::appendBytes (compiled, rawPattern);
        jam::String::appendBytes (compiled, Id::ignoreCaseRegexSuffix);
    }
    else
    {
        jam::String::appendBytes (compiled, rawPattern);
    }

    if (not isWord)
        return compiled;

    jam::String wordCompiled;
    jam::String::appendBytes (wordCompiled, Id::wordRegexPrefix);
    jam::String::appendBytes (wordCompiled, compiled);
    jam::String::appendBytes (wordCompiled, Id::wordRegexSuffix);
    return wordCompiled;
}

Pattern::Pattern (Access,
                  std::unique_ptr<jam::RegExp> newRegExp,
                  std::unique_ptr<jam::RegExpProgram> newProgram,
                  size_t newLiteralSize,
                  std::unique_ptr<jam::LiteralSet> newLiteralSet,
                  jam::String newPatternText,
                  bool newIsCandidateMatch,
                  bool newIsExactLine,
                  bool newIsWord)
    : regExp (std::move (newRegExp)),
      program (std::move (newProgram)),
      literalSize (newLiteralSize),
      literalSet (std::move (newLiteralSet)),
      patternText (std::move (newPatternText)),
      isCandidateMatch (newIsCandidateMatch),
      isExactLine (newIsExactLine),
      isWord (newIsWord)
{
}

size_t Pattern::findCandidate (std::string_view bytes, size_t offset, jam::RegExpAutomaton& automaton) const
{
    assert (offset <= bytes.size());

    if (literalSet != nullptr)
        return literalSet->findNext (bytes, offset);

    if (program != nullptr)
        return automaton.findMatchingLine (*regExp, *program, bytes, offset);

    return offset;
}

bool Pattern::isConfirmed() const noexcept
{
    if (literalSet != nullptr)
        return isCandidateMatch and not isExactLine and not isWord;

    return program != nullptr;
}

std::pair<juce::Result, std::unique_ptr<Pattern>> Pattern::create (juce::Span<const std::string_view> patternTexts,
                                                                   bool isRegex,
                                                                   bool isIgnoreCase,
                                                                   bool isExactLine,
                                                                   bool isWord)
{
    assert (patternTexts.size() > 0);
    const juce::Result validity { getTextsValidity (patternTexts) };

    if (validity.failed()) return { validity, nullptr };

    const jam::String patternText { getJoinedTexts (patternTexts) };
    const bool hasCarriageReturn { patternText.indexOf (static_cast<char> (Chars::carriageReturn)) >= 0 };

    if (patternTexts.size() == 1 and not isRegex)
    {
        const size_t literalSize { patternTexts.front().size() };
        return { juce::Result::ok(), std::make_unique<Pattern> (Access {}, nullptr, nullptr, literalSize, getLiteralSet (getPrefilterLiterals (patternTexts, isIgnoreCase), isIgnoreCase), patternText, not hasCarriageReturn, isExactLine, isWord) };
    }

    const jam::String rawPattern { getRegexSource (patternTexts, isRegex, isIgnoreCase) };
    const jam::String compiledPattern { getCompiledRegexPattern (rawPattern, isIgnoreCase and isRegex, isExactLine, isWord) };

    try
    {
        auto compiled { std::make_unique<jam::RegExp> (compiledPattern) };
        auto program { jam::RegExpProgram::create (*compiled) };
        auto literals (isRegex ? getPrefilterLiterals (compiledPattern, *compiled, isIgnoreCase) : getPrefilterLiterals (patternTexts, isIgnoreCase));
        return { juce::Result::ok(), std::make_unique<Pattern> (Access {}, std::move (compiled), std::move (program), size_t {}, getLiteralSet (std::move (literals), isIgnoreCase), patternText, not isRegex and not hasCarriageReturn, isExactLine, isWord) };
    }
    catch (const std::invalid_argument& error)
    {
        return { Stdio::fail (text::Diagnostics::failRegexInvalid, std::string_view { error.what() }), nullptr };
    }
}

std::pair<juce::Result, Pattern::Captures> Pattern::findNext (std::string_view line, size_t offset) const
{
    if (regExp != nullptr)
        return findSpan (line, offset);

    size_t searchOffset { offset };

    while (true)
    {
        auto [result, captures] { findSpan (line, searchOffset) };

        if (result.failed() or not isWord or captures.isEmpty() or not isWordAdjacent (line, *captures.at (0)))
            return { std::move (result), std::move (captures) };

        searchOffset = getMatchOffset (line, *captures.at (0)) + 1;
    }
}

std::pair<juce::Result, Pattern::Captures> Pattern::findSpan (std::string_view line, size_t offset) const
{
    if (offset > line.size()) return { juce::Result::ok(), Captures {} };

    if (regExp == nullptr)
    {
        const size_t pos { literalSet->findNext (line, offset) };
        const bool isExactMatch { not isExactLine or (offset == 0 and line.size() == literalSize) };
        Captures captures {};

        if (pos < line.size() and isExactMatch) captures.add (line.substr (pos, literalSize));

        return { juce::Result::ok(), std::move (captures) };
    }

    if (program != nullptr and not program->hasEmptyRepetition())
        return { juce::Result::ok(), program->findNext (*regExp, line, offset) };

    return findBacktracked (line, offset);
}

std::pair<juce::Result, Pattern::Captures> Pattern::findBacktracked (std::string_view line, size_t offset) const
{
    try
    {
        return { juce::Result::ok(), regExp->findNext (line, offset) };
    }
    catch (const std::overflow_error&)
    {
        return { Stdio::fail (text::Diagnostics::failRegexSteps, std::string_view { patternText }), Captures {} };
    }
}

std::pair<juce::Result, bool> Pattern::hasMatch (std::string_view line, jam::RegExpAutomaton& automaton) const
{
    if (program != nullptr)
        return { juce::Result::ok(), automaton.hasMatch (*regExp, *program, line) };

    if (regExp == nullptr)
    {
        const auto [result, captures] { findNext (line, 0) };
        return { result, result.wasOk() and captures.size() > 0 };
    }

    const bool isPossible { literalSet == nullptr or literalSet->findNext (line, 0) < line.size() };

    if (isPossible)
    {
        const auto [result, captures] { findBacktracked (line, 0) };
        return { result, result.wasOk() and captures.size() > 0 };
    }

    return { juce::Result::ok(), false };
}

int Pattern::getNumCaptureGroups() const noexcept
{
    if (regExp == nullptr) return 0;

    return regExp->getNumCaptures() - 1;
}
