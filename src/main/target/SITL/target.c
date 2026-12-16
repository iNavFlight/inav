/*
 * This file is part of INAV Project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * Alternatively, the contents of this file may be used under the terms
 * of the GNU General Public License Version 3, as described below:
 *
 * This file is free software: you may copy, redistribute and/or modify
 * it under the terms of the GNU General Public License as published by the
 * Free Software Foundation, either version 3 of the License, or (at your
 * option) any later version.
 *
 * This file is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General
 * Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see http://www.gnu.org/licenses/.
 */

#include <stdint.h>
#include <stdlib.h>
#include <stdbool.h>
#include <math.h>
#include <time.h>
#include <string.h>
#include <stdio.h>
#include <getopt.h>
#include <errno.h>
#include <time.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <signal.h>

#include <platform.h>
#include "target.h"

#include "fc/runtime_config.h"
#include "common/utils.h"
#include "scheduler/scheduler.h"
#include "drivers/system.h"
#include "drivers/persistent.h"
#include "drivers/pwm_mapping.h"
#include "drivers/timer.h"
#include "drivers/serial.h"
#include "drivers/serial_tcp.h"
#include "drivers/sdcard/sdcard_sitl.h"
#include "config/config_streamer.h"
#include "build/version.h"

#include "target/SITL/sim/realFlight.h"
#include "target/SITL/sim/xplane.h"

#include "target/SITL/serial_proxy.h"

// More dummys
const int timerHardwareCount = 0;
timerHardware_t timerHardware[1];
uint32_t SystemCoreClock = 500 * 1e6; // fake 500 MHz;
char _estack = 0 ;
char _Min_Stack_Size = 0;

static pthread_mutex_t mainLoopLock;
static SitlSim_e sitlSim = SITL_SIM_NONE;
static struct timespec start_time;
static uint8_t pwmMapping[MAX_MOTORS + MAX_SERVOS];
static uint8_t mappingCount = 0;
static bool useImu = false;
static bool lockstep = false;
static char *simIp = NULL;
static int simPort = 0;

static char **c_argv;

static void printVersion(void) {
    fprintf(stderr, "INAV %d.%d.%d SITL (%s)\n", FC_VERSION_MAJOR, FC_VERSION_MINOR, FC_VERSION_PATCH_LEVEL, shortGitRevision);
}

static void cleanupAndExit(int code, bool shouldExit) {
    if (sitlSim == SITL_SIM_XPLANE) {
        simXPlaneClose();
    } else if (sitlSim == SITL_SIM_REALFLIGHT) {
        simRealFlightClose();
    }
    pthread_mutex_destroy(&mainLoopLock);

    if (shouldExit) {
        exit(code);
    }
}

static void on_sigint(int sig) {
    UNUSED(sig);
    fprintf(stderr, "\n[SYSTEM] Caught SIGINT, exiting...\n");
    cleanupAndExit(0, true);
}

void systemInit(void) {
    printVersion();
    clock_gettime(CLOCK_MONOTONIC, &start_time);
    fprintf(stderr, "[SYSTEM] Init...\n");

#if !defined(__FreeBSD__)  && !defined(__APPLE__)
    pthread_attr_t thAttr;
    int policy = 0;

    pthread_attr_init(&thAttr);
    pthread_attr_getschedpolicy(&thAttr, &policy);
    pthread_setschedprio(pthread_self(), sched_get_priority_min(policy));
    pthread_attr_destroy(&thAttr);
#endif

    if (pthread_mutex_init(&mainLoopLock, NULL) != 0) {
        fprintf(stderr, "[SYSTEM] Unable to create mainLoop lock.\n");
        exit(1);
    }

    struct sigaction sa;
    sa.sa_handler = on_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, NULL);

    if (sitlSim != SITL_SIM_NONE) {
        fprintf(stderr, "[SIM] Waiting for connection...\n");
    }

    switch (sitlSim) {
        case SITL_SIM_REALFLIGHT:
            if (mappingCount > RF_MAX_PWM_OUTS) {
                fprintf(stderr, "[SIM] Mapping error. RealFligt supports a maximum of %i PWM outputs.", RF_MAX_PWM_OUTS);
                sitlSim = SITL_SIM_NONE;
                break;
            }
            if (simRealFlightInit(simIp, pwmMapping, mappingCount, useImu)) {
                fprintf(stderr, "[SIM] Connection with RealFlight successfully established.\n");
            } else {
                fprintf(stderr, "[SIM] Connection with RealFlight NOT established.\n");
            }
            break;
        case SITL_SIM_XPLANE:
            if (mappingCount > XP_MAX_PWM_OUTS) {
                fprintf(stderr, "[SIM] Mapping error. RealFligt supports a maximum of %i PWM outputs.", XP_MAX_PWM_OUTS);
                sitlSim = SITL_SIM_NONE;
                break;
            }
            if (simXPlaneInit(simIp, simPort, pwmMapping, mappingCount, useImu)) {
                fprintf(stderr, "[SIM] Connection with X-Plane successfully established.\n");
            } else {
                fprintf(stderr, "[SIM] Connection with X-PLane NOT established.\n");
            }
            break;
        default:
          fprintf(stderr, "[SIM] No interface specified. Configurator only.\n");
          break;
    }

    rescheduleTask(TASK_SERIAL, SITL_SERIAL_TASK_US);
}

bool parseMapping(char* mapStr)
{
    char *split = strtok(mapStr, ",");
    char numBuf[2];
    while(split)
    {
        if (strlen(split) != 6) {
            return false;
        }

        if (split[0] == 'M' || split[0] == 'S') {
            memcpy(numBuf, &split[1], 2);
            int pwmOut = atoi(numBuf);
            memcpy(numBuf, &split[4], 2);
            int rOut = atoi(numBuf);
            if (pwmOut < 0 || rOut < 1) {
                return false;
            }
            if (split[0] == 'M') {
                pwmMapping[rOut - 1] = pwmOut - 1;
                pwmMapping[rOut - 1] |= 0x80;
                mappingCount++;
            } else if (split[0] == 'S') {
                pwmMapping[rOut - 1] = pwmOut;
                mappingCount++;
            }
        } else {
            return false;
        }
        split = strtok(NULL, ",");
    }

    return true;
}

OptSerialStopBits_e parseStopBits(const char* optarg){
    if ( strcmp(optarg, "One") == 0 ) {
        return OPT_SERIAL_STOP_BITS_ONE;
    } else if ( strcmp(optarg, "Two") == 0 ) {
        return OPT_SERIAL_STOP_BITS_TWO;
    } else  {
        return OPT_SERIAL_STOP_BITS_INVALID;
    }
}

OptSerialParity_e parseParity(const char* optarg){
    if ( strcmp(optarg, "Even") == 0 ) {
        return OPT_SERIAL_PARITY_EVEN;
    } else if ( strcmp(optarg, "None") == 0 ) {
        return OPT_SERIAL_PARITY_NONE;
    } else if ( strcmp(optarg, "Odd") == 0 ) {
        return OPT_SERIAL_PARITY_ODD;
    } else  {
        return OPT_SERIAL_PARITY_INVALID;
    }
}

void printCmdLineOptions(void)
{
    printVersion();
    fprintf(stderr, "Avaiable options:\n");
    fprintf(stderr, "--path=[path]                  Path and filename of eeprom.bin. If not specified 'eeprom.bin' in program directory is used.\n");
    fprintf(stderr, "--sim=[rf|xp]                  Simulator interface: rf = RealFligt, xp = XPlane. Example: --sim=rf\n");
    fprintf(stderr, "--simip=[ip]                   IP-Address oft the simulator host. If not specified localhost (127.0.0.1) is used.\n");
    fprintf(stderr, "--simport=[port]               Port oft the simulator host.\n");
    fprintf(stderr, "--useimu                       Use IMU sensor data from the simulator instead of using attitude data from the simulator directly (experimental, not recommended).\n");
    fprintf(stderr, "--lockstep                     Run on the simulator's physics time (RealFlight interface only): the clock advances only with each ExchangeData reply. For simulators that step their physics once per request.\n");
    fprintf(stderr, "--serialuart=[uart]            UART number on which serial receiver is configured in SITL, f.e. 3 for UART3\n");
    fprintf(stderr, "--serialport=[serialport]      Host's serial port to which serial receiver/proxy FC is connected, f.e. COM3, /dev/ttyACM3\n");
    fprintf(stderr, "--baudrate=[baudrate]          Serial receiver baudrate (default: 115200).\n");
    fprintf(stderr, "--stopbits=[None|One|Two]      Serial receiver stopbits (default: One).\n");
    fprintf(stderr, "--parity=[Even|None|Odd]       Serial receiver parity (default: None).\n");
    fprintf(stderr, "--fcproxy                      Use inav/betaflight FC as a proxy for serial receiver.\n");
    fprintf(stderr, "--tcpbaseport=[port]           Base TCP port for UART sockets (default: 5760)\n");
    fprintf(stderr, "--sdcard=[path]                Path to a FAT32 SD-card image file. If not specified, no SD card is simulated.\n");
    fprintf(stderr, "--chanmap=[mapstring]          Channel mapping. Maps INAVs motor and servo PWM outputs to the virtual receiver output in the simulator.\n");
    fprintf(stderr, "                               The mapstring has the following format: M(otor)|S(servo)<INAV-OUT>-<RECEIVER-OUT>,... All numbers must have two digits\n");
    fprintf(stderr, "                               For example: Map motor 1 to virtal receiver output 1, servo 1 to output 2 and servo 2 to output 3:\n");
    fprintf(stderr, "                               --chanmap=M01-01,S01-02,S02-03\n");
}

void parseArguments(int argc, char *argv[])
{
    // Stash these so we can rexec on reboot, just like a FC does
    c_argv = calloc(argc+1, sizeof(char *));
    for (int i = 0; i < argc; i++) {
        c_argv[i] = strdup(argv[i]);
    }
    int c;
    while(true) {
        static struct option longOpt[] = {
            {"sim", required_argument, 0, 's'},
            {"useimu", no_argument, 0, 'u'},
            {"lockstep", no_argument, 0, 'l'},
            {"chanmap", required_argument, 0, 'c'},
            {"simip", required_argument, 0, 'i'},
            {"simport", required_argument, 0, 'p'},
            {"help", no_argument, 0, 'h'},
            {"path", required_argument, 0, 'e'},
            {"version", no_argument, 0, 'v'},
            {"serialuart", required_argument, 0, '0'},
            {"serialport", required_argument, 0, '1'},
            {"baudrate", required_argument, 0, '2'},
            {"stopbits", required_argument, 0, '3'},
            {"parity", required_argument, 0, '4'},
            {"fcproxy", no_argument, 0, '5'},
            {"tcpbaseport", required_argument, 0, '6'},
            {"sdcard", required_argument, 0, '7'},
            {NULL, 0, NULL, 0}
        };

        c = getopt_long_only(argc, argv, "s:c:h", longOpt, NULL);
        if (c == -1)
            break;

        switch (c) {
            case 's':
                if (strcmp(optarg, "rf") == 0) {
                    sitlSim = SITL_SIM_REALFLIGHT;
                } else if (strcmp(optarg, "xp") == 0){
                    sitlSim = SITL_SIM_XPLANE;
                } else {
                    fprintf(stderr, "[SIM] Unsupported simulator %s.\n", optarg);
                }
                break;

            case 'c':
                if (!parseMapping(optarg) && sitlSim != SITL_SIM_NONE) {
                    fprintf(stderr, "[SIM] Invalid channel mapping string.\n");
                    printCmdLineOptions();
                    exit(0);
                }
                break;
            case 'p':
                simPort = atoi(optarg);
                break;
            case 'u':
                useImu = true;
                break;
            case 'l':
                lockstep = true;
                break;
            case 'i':
                simIp = optarg;
                break;
            case 'e':
                if (!configFileSetPath(optarg)){
                    fprintf(stderr, "[EEPROM] Invalid path, using eeprom file in program directory\n.");
                }
                break;
            case 'v':
                printVersion();
                exit(0);
            case '0':
                serialUartIndex = atoi(optarg);
                if ( (serialUartIndex<1) || (serialUartIndex>8) ) {
                    fprintf(stderr, "[serialuart] Invalid argument\n.");
                    exit(0);
                }
                break;
            case '1':
                if ( (strlen(optarg)<1) || (strlen(optarg)>63) ) {
                    fprintf(stderr, "[serialport] Invalid argument\n.");
                    exit(0);
                } else {
                    strcpy( serialPort, optarg );
                }
                break;
            case '2':
                serialBaudRate = atoi(optarg);
                if ( serialBaudRate < 1200 )
                {
                    fprintf(stderr, "[baudrate] Invalid argument\n.");
                    exit(0);
                }
                break;
            case '3':
                serialStopBits = parseStopBits(optarg);
                if ( serialStopBits == OPT_SERIAL_STOP_BITS_INVALID )
                {
                    fprintf(stderr, "[stopbits] Invalid argument\n.");
                    exit(0);
                }
                break;

            case '4':
                serialParity = parseParity(optarg);
                if ( serialParity== OPT_SERIAL_PARITY_INVALID )
                {
                    fprintf(stderr, "[parity] Invalid argument\n.");
                    exit(0);
                }
                break;
            case '5':
                serialFCProxy = true;
                break;
            case '6': {
                char *endptr = NULL;
                long basePort = strtol(optarg, &endptr, 10);
                if ((endptr == NULL) || (*endptr != '\0') || basePort <= 0 || basePort > UINT16_MAX || basePort + SERIAL_PORT_COUNT - 1 > UINT16_MAX) {
                    fprintf(stderr, "[tcpbaseport] Invalid argument\n.");
                    exit(0);
                }
                tcpBasePort = (uint16_t)basePort;
                break;
            }
            case '7':
                if (!sdcardSitlSetPath(optarg)) {
                    fprintf(stderr, "[SDCARD] Invalid image path, no SD card will be simulated\n.");
                }
                break;

            default:
                printCmdLineOptions();
                exit(0);
        }
    }

    if (simIp == NULL) {
        simIp = malloc(10);
        strcpy(simIp, "127.0.0.1");
    }
}


bool lockMainPID(void) {
    return pthread_mutex_trylock(&mainLoopLock) == 0;
}

void unlockMainPID(void)
{
    pthread_mutex_unlock(&mainLoopLock);
}

// Lockstep clock (--lockstep). Once the main loop runs, INAV's time is the
// m-currentPhysicsTime-SEC of the latest ExchangeData reply
// (sim/realFlight.c) in whole microseconds plus a fixed offset, so it
// advances only as the simulator steps: a stalled or paused simulator pauses
// the flight controller with it, and every task runs at its rate in
// simulated time. During boot, including the exchanges made by init, time is
// the host's monotonic clock. The next ExchangeData, which carries the
// outputs answering a reply, is sent only after a main-loop scheduler pass
// that began at the reply's time found no task due (simLockstepLoopPass):
// the gyro, the PID loop and every other task due at that time run first, as
// on a real flight controller between two gyro samples, so the simulator
// cannot starve them. delay() and delayMicroseconds() stay on the host clock.
static bool simLoopRunning = false;
static bool simClockActive = false;
static int64_t simClockOffsetUs = 0;
static uint64_t simClockUs = 0;
// the clock value whose reply is owed an answer, and the last one answered
static uint64_t simAnswerOwedUs = 0;
static uint64_t simAnsweredUs = 0;
static pthread_mutex_t simClockLock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t simClockMoved = PTHREAD_COND_INITIALIZER;
static pthread_cond_t simClockAnswered = PTHREAD_COND_INITIALIZER;
// Scheduler passes at one simulated time before the answer goes anyway: an
// event-driven task signalled on every check must not hold the simulator up.
#define SIM_MAX_BUSY_PASSES 100
// Host time the idle main loop waits for the clock to move before it polls
// the serial proxy and loopback again.
#define SIM_IDLE_WAIT_US 10000

static uint64_t microsReal(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);

    return (now.tv_sec - start_time.tv_sec) * 1000000 + (now.tv_nsec - start_time.tv_nsec) / 1000;
}

static void deadlineAfterUs(struct timespec *ts, uint64_t us)
{
    clock_gettime(CLOCK_REALTIME, ts);
    const uint64_t ns = (uint64_t)ts->tv_nsec + us * 1000;
    ts->tv_sec += ns / 1000000000;
    ts->tv_nsec = ns % 1000000000;
}

bool simLockstepEnabled(void)
{
    return lockstep;
}

bool simLockstepActive(void)
{
    return __atomic_load_n(&simClockActive, __ATOMIC_ACQUIRE);
}

void simLockstepSetTime(int64_t physicsUs)
{
    if (!__atomic_load_n(&simLoopRunning, __ATOMIC_ACQUIRE)) {
        // boot: init code may wait on millis() before the main loop runs
        return;
    }
    pthread_mutex_lock(&simClockLock);
    if (!simClockActive) {
        // continue from the boot clock, 1 ms on
        simClockOffsetUs = (int64_t)microsReal() + 1000 - physicsUs;
    }
    const int64_t clockUs = physicsUs + simClockOffsetUs;
    // never backwards: a repeated time does not move the clock and is owed
    // no new answer
    if (clockUs > 0 && (uint64_t)clockUs > simClockUs) {
        __atomic_store_n(&simClockUs, (uint64_t)clockUs, __ATOMIC_RELEASE);
        simAnswerOwedUs = (uint64_t)clockUs;
        pthread_cond_broadcast(&simClockMoved);
    }
    __atomic_store_n(&simClockActive, true, __ATOMIC_RELEASE);
    pthread_mutex_unlock(&simClockLock);
}

bool simLockstepWaitAnswered(uint32_t timeoutMs)
{
    struct timespec deadline;
    deadlineAfterUs(&deadline, (uint64_t)timeoutMs * 1000);
    pthread_mutex_lock(&simClockLock);
    while (simAnsweredUs != simAnswerOwedUs) {
        if (pthread_cond_timedwait(&simClockAnswered, &simClockLock, &deadline) == ETIMEDOUT) {
            break;
        }
    }
    const bool answered = simAnsweredUs == simAnswerOwedUs;
    pthread_mutex_unlock(&simClockLock);
    return answered;
}

void simLockstepLoopPass(void)
{
    // the clock when this pass began: when the previous call returned
    static uint64_t passStartUs = 0;
    static uint32_t lastExecutions = 0;
    static uint32_t busyPasses = 0;
    if (!simLockstepActive()) {
        __atomic_store_n(&simLoopRunning, true, __ATOMIC_RELEASE);
        return;
    }
    const uint32_t executions = schedulerTaskExecutionCount();
    const bool ranTask = executions != lastExecutions;
    lastExecutions = executions;
    pthread_mutex_lock(&simClockLock);
    const uint64_t owedUs = simAnswerOwedUs;
    // a pass that began before the reply moved the clock proves nothing
    if (owedUs != simAnsweredUs && passStartUs == owedUs) {
        if (!ranTask || ++busyPasses >= SIM_MAX_BUSY_PASSES) {
            // every task due at this simulated time has run: answer
            simAnsweredUs = owedUs;
            busyPasses = 0;
            pthread_cond_broadcast(&simClockAnswered);
        }
    } else {
        busyPasses = 0;
    }
    if (simAnsweredUs == simAnswerOwedUs) {
        // nothing can become due before the clock moves
        struct timespec deadline;
        deadlineAfterUs(&deadline, SIM_IDLE_WAIT_US);
        pthread_cond_timedwait(&simClockMoved, &simClockLock, &deadline);
    }
    passStartUs = simClockUs;
    pthread_mutex_unlock(&simClockLock);
}

// Replacements for system functions
timeUs_t micros(void) {
    if (simLockstepActive()) {
        return (timeUs_t)__atomic_load_n(&simClockUs, __ATOMIC_ACQUIRE);
    }
    return (timeUs_t)microsReal();
}

uint64_t microsISR(void)
{
    return micros();
}

uint32_t millis(void) {
    return (uint32_t)(micros() / 1000);
}

void delayMicroseconds(timeUs_t us)
{
    usleep(us);
}

void delay(timeMs_t ms)
{
    delayMicroseconds(ms * 1000UL);
}

void systemReset(void)
{
    fprintf(stderr, "[SYSTEM] Reset\n");
    cleanupAndExit(0, false);
#if defined(__CYGWIN__) || defined(__APPLE__) || GCC_MAJOR < 12
    for(int j = 3; j < 1024; j++) {
        close(j);
    }
#else
    closefrom(3);
#endif
    serialProxyClose();
    execvp(c_argv[0], c_argv); // restart
}

// The RTC backup registers outlive a soft reset; the environment outlives the execvp() above the same way
#define SITL_RESET_REASON_ENV "INAV_SITL_RESET_REASON"

uint32_t persistentObjectRead(persistentObjectId_e id)
{
    const char *value = (id == PERSISTENT_OBJECT_RESET_REASON) ? getenv(SITL_RESET_REASON_ENV) : NULL;
    return value ? strtoul(value, NULL, 10) : RESET_NONE;
}

void persistentObjectWrite(persistentObjectId_e id, uint32_t value)
{
    if (id == PERSISTENT_OBJECT_RESET_REASON) {
        char text[12];
        snprintf(text, sizeof(text), "%u", (unsigned)value);
        setenv(SITL_RESET_REASON_ENV, text, 1);
    }
}

void systemResetToBootloader(void)
{
    fprintf(stderr, "[SYSTEM] Reset to bootloader\n");
    cleanupAndExit(0, true);
}

void failureMode(failureMode_e mode) {
    fprintf(stderr, "[SYSTEM] Failure mode %d\n", mode);
    while (true) {
        delay(1000);
    };
}

// Even more dummys and stubs
uint32_t getEscUpdateFrequency(void)
{
    return 400;
}

pwmInitError_e getPwmInitError(void)
{
    return PWM_INIT_ERROR_NONE;
}

const char *getPwmInitErrorMessage(void)
{
    return "No error";
}

void IOConfigGPIO(IO_t io, ioConfig_t cfg)
{
    UNUSED(io);
    UNUSED(cfg);
}

void timerInit(void) {
    // NOP
}

bool isMPUSoftReset(void)
{
    return false;
}

int lookupAddress (char *name, int port, int type, struct sockaddr *addr, socklen_t* len )
{
    struct addrinfo *servinfo, *p;
    struct addrinfo hints = {.ai_family = AF_UNSPEC, .ai_socktype = type, .ai_flags = AI_V4MAPPED|AI_ADDRCONFIG};
    if (name == NULL) {
	hints.ai_flags |= AI_PASSIVE;
    }
  /*
    This nonsense is to uniformly deliver the same sa_family regardless of whether
    name is NULL or non-NULL ** ON LINUX **
    Otherwise, at least on Linux, we get
    - V6,V4 for the non-null case and
    - V4,V6 for the null case, regardless of gai.conf
    Which may confuse consumers
    FreeBSD and Windows behave consistently, giving V6 for Ipv6 enabled stacks
    unless a quad dotted address is specified (or a name resolveds to V4,
    or system policy enforces IPv4 over V6
  */
    struct addrinfo *p4 = NULL;
    struct addrinfo *p6 = NULL;

    int result;
    char aport[16];
    snprintf(aport, sizeof(aport), "%d", port);

    if ((result = getaddrinfo(name, aport, &hints, &servinfo)) != 0) {
        fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(result));
        return result;
    } else {
	for(p = servinfo; p != NULL; p = p->ai_next) {
	    if(p->ai_family == AF_INET6)
		p6 = p;
	    else if(p->ai_family == AF_INET)
		p4 = p;
	}

	if (p6 != NULL)
	    p = p6;
	else if (p4 != NULL)
	    p = p4;
	else
	    return -1;
	memcpy(addr, p->ai_addr, p->ai_addrlen);
	*len = p->ai_addrlen;
	freeaddrinfo(servinfo);
    }
    return 0;
}

char *prettyPrintAddress(struct sockaddr* p, char *outbuf, size_t buflen)
{
    if (buflen < IPADDRESS_PRINT_BUFLEN) {
	return NULL;
    }
    char *bufp = outbuf;
    void *addr;
    uint16_t port;
    if (p->sa_family == AF_INET6) {
	struct sockaddr_in6 * ip = (struct sockaddr_in6*)p;
	addr = &ip->sin6_addr;
	port = ntohs(ip->sin6_port);
    } else {
	struct sockaddr_in * ip = (struct sockaddr_in*)p;
	port = ntohs(ip->sin_port);
	addr = &ip->sin_addr;
    }
    const char *res = inet_ntop(p->sa_family, addr, outbuf+1, buflen-1);
    if (res != NULL) {
	char *ptr = (char*)res+strlen(res);
	if (p->sa_family == AF_INET6) {
	    *bufp ='[';
	    *ptr++ = ']';
	} else {
	    bufp++;
	}
	sprintf(ptr, ":%d", port);
	return bufp;
    }
    return NULL;
}
