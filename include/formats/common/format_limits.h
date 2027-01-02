#pragma once

#include <stddef.h>

namespace format_limits {

static const size_t kMaxCbzCoverEntryBytes = 64u * 1024u * 1024u;
static const size_t kMaxCbzPageEntryBytes = 64u * 1024u * 1024u;
// Bound ZIP allocation before reading or inflating an entry into RAM.
inline size_t SafeLocalCbzEntryBytes(bool modern){return (modern?24u:12u)*1024u*1024u;}

} // namespace format_limits
