#pragma once

// Compatibility umbrella header.
//
// CivStats, FullStats and NamedStats each have their own header and translation
// unit now (models/CivStats.*, models/FullStats.*, models/NamedStats.*) -
// previously they were duplicated between this file and models/CivStats.hpp,
// which gave the linker two definitions of every symbol.
//
// Including this header keeps older translation units working.

#include "models/CivStats.hpp"
#include "models/FullStats.hpp"
#include "models/NamedStats.hpp"
