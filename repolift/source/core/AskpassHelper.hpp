/*
 * RepoLift — tiny SSH_ASKPASS helper mode.
 * Author: Kowolik Krzysztof (Z3r[0x30])
 *
 * ssh-keygen (and ssh) can ask a helper program for a passphrase instead of prompting on a
 * terminal. Instead of writing a throw-away shell script to disk (it would have to live in a
 * directory that allows executing files, and a freshly written file can even refuse to run with
 * "Text file busy"), RepoLift starts itself as that helper:
 *
 *   1. SshManager sets  SSH_ASKPASS=<path of this executable>
 *                        SSH_ASKPASS_REQUIRE=force
 *                        REPOLIFT_ASKPASS_SECRET=<passphrase>   (environment of the child only)
 *   2. main() calls isHelperInvocation() before anything else; when it is true the process just
 *      prints the secret and exits, so no window and no event loop are ever created.
 *
 * The passphrase therefore never appears on a command line and never touches the disk.
 */
#pragma once

#include <cstdio>
#include <cstdlib>

namespace rl::askpass {

/// Name of the environment variable that carries the secret to the helper process.
inline constexpr const char* kSecretVariable = "REPOLIFT_ASKPASS_SECRET";

/// True when this process was started by ssh / ssh-keygen as a passphrase helper.
[[nodiscard]] inline bool isHelperInvocation()
{
    return std::getenv(kSecretVariable) != nullptr;
}

/// Prints the secret followed by a newline (the protocol of SSH_ASKPASS) and returns the exit code.
[[nodiscard]] inline int runHelper()
{
    const char* secret = std::getenv(kSecretVariable);
    if (secret == nullptr) {
        return 1;
    }
    std::fputs(secret, stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
    return 0;
}

} // namespace rl::askpass
