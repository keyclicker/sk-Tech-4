// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Where a program finds the channel to the one that started it: one end of a
// socketpair(), after stdin, stdout and stderr
constexpr int CHANNEL_DESCRIPTOR = 3;
