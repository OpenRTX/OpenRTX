/*
 * SPDX-FileCopyrightText: Copyright 2023 LISTENAI
 * SPDX-FileCopyrightText: Copyright 2026 OpenRTX Contributors
 *
 * SPDX-License-Identifier: Apache-2.0
 *
 * Adapted from the LSF client code of ListenAI's CSK6 Zephyr SDK.
 */

#ifndef LSF_DSP_H
#define LSF_DSP_H

/**
 * Load the DSP firmware and start the DSP.
 */
void lsfDsp_init(void);

/**
 * Stop the DSP and hold it in reset.
 *
 * A reset of the application core leaves the DSP running: stop it before
 * rebooting, so it does not raise interrupts while the next boot starts.
 */
void lsfDsp_terminate(void);

#endif /* LSF_DSP_H */
