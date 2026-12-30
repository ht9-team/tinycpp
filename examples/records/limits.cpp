#include "policy.h"
#include "defaults.h"

// This archive member exports only a data symbol. Its relocation names
// the second field of a translation-unit-local object.
struct Limits { int minimum; int maximum; };
static Limits limits{0, default_limit};
int &Policy::limit = limits.maximum;
