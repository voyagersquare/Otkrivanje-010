// Otkrivanje - nazivi tonaliteta i notacije (klasična, Camelot, Open Key)
#pragma once

#include <string>

namespace otk
{

enum class KeyNotation
{
    Standard,   // npr. "A mol", "C dur"
    Short,      // npr. "Am", "C"
    Camelot,    // npr. "8A", "8B"
    OpenKey     // npr. "1m", "1d"
};

/** Naziv tonike (0 = C ... 11 = B) s uobičajenim povisilicama/snizilicama za dur/mol. */
std::string tonicName (int tonic, bool minor);

/** "A mol" / "C dur" */
std::string keyNameStandard (int tonic, bool minor);

/** "Am" / "C" */
std::string keyNameShort (int tonic, bool minor);

/** Camelot oznaka, npr. "8A" (A mol) ili "8B" (C dur). */
std::string camelot (int tonic, bool minor);

/** Open Key oznaka (Traktor), npr. "1m" (A mol) ili "1d" (C dur). */
std::string openKey (int tonic, bool minor);

std::string keyName (int tonic, bool minor, KeyNotation notation);

/** Broj na Camelot kotaču (1..12). */
int camelotNumber (int tonic, bool minor);

/** Parsira naziv tonaliteta ("Am", "A minor", "F# major", "Gbm", "8A", "1d", ...).
    Vraća false ako ne uspije. */
bool parseKey (const std::string& text, int& tonic, bool& minor);

/** MIREX ocjena sličnosti procijenjenog i točnog tonaliteta:
    1.0 točno, 0.5 kvinta, 0.3 paralelni (relativni) dur/mol, 0.2 istoimeni dur/mol, 0 inače. */
double mirexKeyScore (int estTonic, bool estMinor, int refTonic, bool refMinor);

} // namespace otk
