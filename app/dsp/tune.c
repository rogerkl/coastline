/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Roger Klaveness */
/* The measured laws (tune.h says what each is and which take it comes from). One point a clock hour, 7:00 to 5:00. */
#include "tune.h"

const float SLOPE_T[11] = {0.00083f, 0.00106f, 0.0020f, 0.0044f, 0.0103f, 0.0306f, 0.099f, 0.287f, 0.746f, 1.79f, 5.18f};
const float SLOPE_B[11] = {-2.759f, -2.059f, -1.098f, 0.0f, 0.676f, 1.344f, 2.224f, 3.054f, 4.348f, 5.410f, 5.762f};

const float ONSET_T[11] = {0.002f, 0.01125f, 0.02125f, 0.06125f, 0.140f, 0.3175f, 0.575f, 0.831f, 1.2875f, 2.775f, 4.8375f};
const float DECAY_T[11] = {0.006f, 0.012f, 0.128f, 0.470f, 1.19f, 2.17f, 3.92f, 6.40f, 9.96f, 22.0f, 44.0f};
const float CONTOUR_B[11] = {0.0f, 0.50f, 1.32f, 2.11f, 2.89f, 3.68f, 4.33f, 5.12f, 5.90f, 7.43f, 7.43f};
const float SUSTAIN_V[11] = {0.0f, 0.52f, 1.62f, 2.40f, 2.86f, 3.30f, 3.97f, 4.64f, 5.61f, 7.43f, 9.1f};

/* c = 0, 0.1 .. 1.2 */
const float LPG_FC[LPG_N] = {105.0f, 137.0f, 178.0f, 233.0f, 312.0f, 401.0f, 499.0f, 685.0f, 977.0f, 1392.0f, 2727.0f,
                             7431.0f, 11200.0f};
const float LPG_GAIN[LPG_N] = {0.0f, 0.0f, 0.083f, 0.219f, 0.356f, 0.479f, 0.588f, 0.722f, 0.903f, 0.991f, 1.0f, 1.0f, 1.0f};

const float BAL_FUND[11] = {1.0f, 0.748f, 0.608f, 0.505f, 0.387f, 0.281f, 0.203f, 0.051f, 0.0f, 0.0f, 0.0f};
const float BAL_OVR[11] = {0.0f, 0.212f, 0.342f, 0.428f, 0.543f, 0.620f, 0.694f, 0.822f, 0.942f, 1.0f, 1.0f};

const float OVT_TRI[11] = {0.856f, 0.824f, 0.754f, 0.581f, 0.481f, 0.385f, 0.280f, 0.168f, 0.024f, 0.0f, 0.0f};
const float OVT_SPIKE[11] = {0.0f, 0.0f, 0.135f, 0.35f, 0.42f, 0.627f, 0.696f, 0.70f, 0.938f, 0.969f, 1.0f};
const float OVT_SLOPE[11] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.030f, 0.060f, 0.096f};

const float MULT_G[11] = {0.0f, 1.0f, 2.3f, 3.0f, 4.0f, 4.6f, 5.8f, 7.4f, 8.6f, 10.2f, 10.7f};
