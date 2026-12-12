/*
 * This file is part of INAV.
 *
 * INAV is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * INAV is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with INAV.  If not, see <http://www.gnu.org/licenses/>.
 */


#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "platform.h"

#include "build/version.h"

#include "common/printf.h"
#include "common/string_light.h"
#include "common/utils.h"

#include "drivers/serial.h"

#include "fc/cli.h"
#include "fc/fc_core.h"
#include "fc/runtime_config.h"

#include "flight/servo_tester.h"

#include "io/serial.h"

#include "sensors/battery.h"

/*
 * Stands in for cli.c in a SERVO_TESTER=ONLY build, mainly because the Configurator's
 * flasher asks for the bootloader through the CLI. No diff or dump: without the settings
 * of everything left out it would pass for a full backup, and restoring that resets the rest.
 */

bool cliMode = false;

static serialPort_t *cliPort;
static char cliBuffer[64];
static unsigned bufferIndex;

static void cliPrint(const char *str)
{
    serialWriteBuf(cliPort, (const uint8_t *)str, strlen(str));
}

static void cliPrompt(void)
{
    cliPrint("\r\n# ");
}

static void cliReboot(bool bootLoader)
{
    cliPrint("\r\nRebooting");
    waitForSerialPortToFinishTransmitting(cliPort);
    fcReboot(bootLoader);
}

static bool isCommand(const char *name)
{
    const size_t length = strlen(name);
    return !sl_strncasecmp(cliBuffer, name, length) && !sl_isalnum((unsigned char)cliBuffer[length]);
}

static void cliExecute(void)
{
    if (isCommand("dfu")) {
        cliPrint("\r\nRestarting in DFU mode");
        cliReboot(true);
    } else if (isCommand("exit")) {
        cliReboot(false);
    } else if (isCommand("save")) {
        cliPrint("### ERROR: The servo tester stores no settings");
        cliReboot(false);
    } else if (isCommand("status")) {
        char line[96];
        tfp_snprintf(line, sizeof(line), "Battery: %d.%02d V\r\nServo tester channels: %d\r\nArming disabled flags:%s",
            getBatteryVoltage() / 100, getBatteryVoltage() % 100, servoTesterGetChannelCount(),
            ARMING_FLAG(ARMING_DISABLED_SERVO_TESTER) ? " SERVOTEST" : "");
        cliPrint(line);
    } else if (isCommand("version")) {
        cliPrint("# " FC_FIRMWARE_NAME "/");
        cliPrint(targetName);
        cliPrint(" " FC_VERSION_STRING " servo tester only (");
        cliPrint(shortGitRevision);
        cliPrint(")");
    } else if (isCommand("help")) {
        cliPrint("Servo tester only, the stored settings stay as they are\r\n"
                 "dfu - DFU mode on reboot\r\nexit\r\nhelp\r\nstatus\r\nversion");
    } else {
        cliPrint("### ERROR: Unknown command, try 'help'");
    }
}

void cliProcess(void)
{
    while (serialRxBytesWaiting(cliPort)) {
        const char c = serialRead(cliPort);

        if (c == '\r' || c == '\n') {
            if (bufferIndex == 0) {
                continue;
            }
            cliBuffer[bufferIndex] = '\0';
            bufferIndex = 0;
            cliPrint("\r\n");
            // A comment is no command: the flasher enters with several #, some may end up here
            if (cliBuffer[0] != '#') {
                cliExecute();
            }
            cliPrompt();
        } else if (c == 127) {
            if (bufferIndex) {
                bufferIndex--;
                cliPrint("\010 \010");
            }
        } else if (c >= ' ' && c <= '~' && bufferIndex < sizeof(cliBuffer) - 1) {
            cliBuffer[bufferIndex++] = c;
            serialWrite(cliPort, c);
        }
    }
}

void cliEnter(serialPort_t *serialPort)
{
    cliMode = true;
    cliPort = serialPort;

    // The flasher goes on at the word CLI and must not take what follows for its first answer
    cliPrint("\r\nServo tester only, type 'exit' to return, or 'help'\r\nEntering CLI\r\n");
    cliPrompt();
}

void cliInit(const serialConfig_t *serialConfig)
{
    UNUSED(serialConfig);
}
