/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef KA_PEAKS_H
#define KA_PEAKS_H

/* --peaks FILE: decode the file once, cheaply (mono-ish at 8 kHz), and
 * print the heat bar's data: one line, "peaks N " then 2*N hex bytes,
 * a peak and an RMS (0-255) per bucket. Nothing on failure. */
int ka_peaks(const char *location);

#endif
