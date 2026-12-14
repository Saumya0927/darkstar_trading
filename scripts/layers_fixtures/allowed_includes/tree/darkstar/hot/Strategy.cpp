#include "darkstar/hot/Strategy.h"
#include "darkstar/hot/internal/Book.h"
#include "darkstar/core/Ring.h"
#include "darkstar/messages/Reader.h"
#include "darkstar/messages/wire/Format.h"
#if __has_include(<dhft/Check.h>)
#include <dhft/Check.h>
#endif
int decide() { return strategy() + book() + ring_size() + reader() + format(); }
