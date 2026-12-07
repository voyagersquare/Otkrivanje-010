#include "otk/KeyNotation.h"

#include <algorithm>
#include <cctype>

namespace otk
{

namespace
{
    int wrap12 (int v) { return ((v % 12) + 12) % 12; }

    const char* const majorNames[12] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    const char* const minorNames[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B" };

    std::string lower (std::string s)
    {
        std::transform (s.begin(), s.end(), s.begin(), [] (unsigned char c) { return (char) std::tolower (c); });
        return s;
    }

    std::string trim (const std::string& s)
    {
        const auto b = s.find_first_not_of (" \t\r\n\"'");
        if (b == std::string::npos)
            return {};
        const auto e = s.find_last_not_of (" \t\r\n\"'");
        return s.substr (b, e - b + 1);
    }
}

std::string tonicName (int tonic, bool minor)
{
    tonic = wrap12 (tonic);
    return minor ? minorNames[tonic] : majorNames[tonic];
}

std::string keyNameStandard (int tonic, bool minor)
{
    return tonicName (tonic, minor) + (minor ? " mol" : " dur");
}

std::string keyNameShort (int tonic, bool minor)
{
    return tonicName (tonic, minor) + (minor ? "m" : "");
}

int camelotNumber (int tonic, bool minor)
{
    tonic = wrap12 (tonic);
    // Dur: C = 8B, svaka kvinta gore +1. Mol: A = 8A.
    const int ref = minor ? 9 : 0;               // A mol / C dur
    const int fifths = wrap12 ((tonic - ref) * 7); // broj kvinti od referentnog tonaliteta
    return wrap12 (7 + fifths) + 1;              // 8 za referentni
}

std::string camelot (int tonic, bool minor)
{
    return std::to_string (camelotNumber (tonic, minor)) + (minor ? "A" : "B");
}

std::string openKey (int tonic, bool minor)
{
    const int n = wrap12 (camelotNumber (tonic, minor) - 8) + 1; // 8 -> 1
    return std::to_string (n) + (minor ? "m" : "d");
}

std::string keyName (int tonic, bool minor, KeyNotation notation)
{
    switch (notation)
    {
        case KeyNotation::Standard: return keyNameStandard (tonic, minor);
        case KeyNotation::Short:    return keyNameShort (tonic, minor);
        case KeyNotation::Camelot:  return camelot (tonic, minor);
        case KeyNotation::OpenKey:  return openKey (tonic, minor);
    }
    return keyNameStandard (tonic, minor);
}

bool parseKey (const std::string& textIn, int& tonic, bool& minor)
{
    std::string t = lower (trim (textIn));
    if (t.empty())
        return false;

    // Camelot (npr. "8a", "12b") ili Open Key ("1m", "10d")
    if (std::isdigit ((unsigned char) t[0]))
    {
        size_t i = 0;
        int num = 0;
        while (i < t.size() && std::isdigit ((unsigned char) t[i]))
            num = num * 10 + (t[i++] - '0');
        if (num < 1 || num > 12 || i >= t.size())
            return false;
        const char c = t[i];
        int camelotNum = num;
        bool isMinor;
        if (c == 'a' || c == 'b')
        {
            isMinor = (c == 'a');
        }
        else if (c == 'm' || c == 'd')
        {
            isMinor = (c == 'm');
            camelotNum = wrap12 (num - 1 + 7) + 1; // Open Key 1 -> Camelot 8
        }
        else
            return false;

        for (int k = 0; k < 12; ++k)
            if (camelotNumber (k, isMinor) == camelotNum)
            {
                tonic = k;
                minor = isMinor;
                return true;
            }
        return false;
    }

    static const int letterToPc[7] = { 9, 11, 0, 2, 4, 5, 7 }; // a b c d e f g
    const char letter = t[0];
    if (letter < 'a' || letter > 'g')
        return false;

    int pc = letterToPc[letter - 'a'];
    size_t i = 1;
    while (i < t.size())
    {
        if (t[i] == '#' || t.compare (i, 3, "\xe2\x99\xaf") == 0) // # ili ♯
        {
            ++pc;
            i += (t[i] == '#') ? 1 : 3;
        }
        else if (t[i] == 'b' && ! (i + 1 < t.size() && std::isalpha ((unsigned char) t[i + 1]) && t[i + 1] != 'm'))
        {
            // 'b' kao snizilica (ali ne kao početak riječi npr. "bass")
            --pc;
            ++i;
        }
        else if (t.compare (i, 3, "\xe2\x99\xad") == 0) // ♭
        {
            --pc;
            i += 3;
        }
        else
            break;
    }

    std::string rest = trim (t.substr (i));
    // ukloni separatore
    rest.erase (std::remove_if (rest.begin(), rest.end(), [] (char c) { return c == ' ' || c == ':' || c == '-' || c == '_'; }), rest.end());

    bool isMinor = false;
    if (rest.empty() || rest == "maj" || rest == "major" || rest == "dur" || rest == "ionian")
        isMinor = false;
    else if (rest == "m" || rest == "min" || rest == "minor" || rest == "mol" || rest == "moll" || rest == "aeolian")
        isMinor = true;
    else
        return false;

    tonic = wrap12 (pc);
    minor = isMinor;
    return true;
}

double mirexKeyScore (int estTonic, bool estMinor, int refTonic, bool refMinor)
{
    estTonic = wrap12 (estTonic);
    refTonic = wrap12 (refTonic);

    if (estTonic == refTonic && estMinor == refMinor)
        return 1.0;

    if (estMinor == refMinor)
    {
        const int d = wrap12 (estTonic - refTonic);
        if (d == 7 || d == 5)
            return 0.5;
        return 0.0;
    }

    // relativni (paralelni u hrv. terminologiji): C dur <-> A mol
    if (! refMinor && estMinor && wrap12 (refTonic - 3) == estTonic)
        return 0.3;
    if (refMinor && ! estMinor && wrap12 (refTonic + 3) == estTonic)
        return 0.3;

    // istoimeni: C dur <-> C mol
    if (estTonic == refTonic)
        return 0.2;

    return 0.0;
}

} // namespace otk
