# UM324xF Vendor SDK and USB Stack

Trimmed low-layer peripheral drivers, CMSIS device headers, and CherryUSB device stack used by the Unicmicro UM324xF (UM3241F / UM3247F, Cortex-M4F) port of INAV.

All files in this directory are distributed under the **Apache License 2.0** (`SPDX-License-Identifier: Apache-2.0`, compatible with GNU GPL v3); see [`LICENSE`](LICENSE) for the full license text.

## Contents

| Directory | Upstream / Version | Description |
|---|---|---|
| `Drivers/CMSIS/Device/UM/UM324xF/Include` | UM324xF CMSIS Device V1.0.0 (Apache-2.0) | `um324xf.h` register definitions and `system_um324xf.h` (ARM CMSIS Core headers are shared from `lib/main/CMSIS/Core/Include`) |
| `Drivers/UM324xF_LL_Driver` | UM324xF LL Driver V1.0.0 (Apache-2.0) | Low-layer peripheral drivers (`Inc/`, `Src/`), trimmed to modules compiled by INAV |
| `Middlewares/UM/CherryUSB-1.6.0` | CherryUSB 1.6.0 (Apache-2.0) | USB device core, CDC-ACM class, MSC class, and UM324xF device controller port (`port/um/`) |

The CMSIS-SVD register description file is placed at `dev/svd/UM324xF.svd` to integrate with INAV's `svd_<target>` CMake targets.
