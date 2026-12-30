#include <measure.h>

// This archive member deliberately exports only weak template definitions.
template bool Threshold::above<int>(int) const;
template bool Threshold::above<int>(int *) const;
