// Reads what the other side sent: libc++'s extensive checks in this file, on every platform that compiles it.
#undef _LIBCPP_HARDENING_MODE
#define _LIBCPP_HARDENING_MODE _LIBCPP_HARDENING_MODE_EXTENSIVE

#include "v2/SignalingConnection.h"

namespace tgcalls {

SignalingConnection::SignalingConnection() {
}

}
