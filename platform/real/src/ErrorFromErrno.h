#pragma once

#include "darkstar/platform/Error.h"

#include <cerrno>

namespace darkstar::platform {

inline Error error_from_errno(int code, Error::Operation operation) noexcept {
    Error::Kind kind = Error::Kind::io;
    switch (code) {
    case ECONNREFUSED:
        kind = Error::Kind::refused;
        break;
    case ENETUNREACH:
    case EHOSTUNREACH:
        kind = Error::Kind::unreachable;
        break;
    case EADDRINUSE:
        kind = Error::Kind::address_in_use;
        break;
    case ENOENT:
        kind = Error::Kind::not_found;
        break;
    case EACCES:
    case EPERM:
        kind = Error::Kind::permission;
        break;
    case ENOSPC:
    case EDQUOT:
        kind = Error::Kind::disk_full;
        break;
    case EBADF:
    case EPIPE:
    case ENOTCONN:
        kind = Error::Kind::closed;
        break;
    case EINVAL:
    case EADDRNOTAVAIL:
    case EDESTADDRREQ:
    case EMSGSIZE:
        kind = Error::Kind::invalid;
        break;
    default:
        break;
    }
    return Error{kind, operation, code};
}

}  // namespace darkstar::platform
