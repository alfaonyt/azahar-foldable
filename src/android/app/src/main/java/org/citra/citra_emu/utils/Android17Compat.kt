// SPDX-License-Identifier: GPL-3.0-or-later
package org.citra.citra_emu.utils

/**
 * Android 17 constants used by the local-network permission flow.
 *
 * They are compile-time values, so referencing them directly lets the
 * API 36 toolchain build the app while preserving Android 17 runtime
 * permission enforcement and the upstream target SDK of 37.
 */
object Android17Compat {
    const val API_LEVEL = 37
    const val ACCESS_LOCAL_NETWORK = "android.permission.ACCESS_LOCAL_NETWORK"
}
