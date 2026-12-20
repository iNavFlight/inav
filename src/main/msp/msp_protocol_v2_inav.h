/*
 * This file is part of INAV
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

// INAV specific IDs start from 0x2000
// See https://github.com/iNavFlight/inav/wiki/MSP-V2#msp-v2-message-catalogue

#define MSP2_INAV_STATUS                        0x2000
#define MSP2_INAV_OPTICAL_FLOW                  0x2001
#define MSP2_INAV_ANALOG                        0x2002
#define MSP2_INAV_MISC                          0x2003
#define MSP2_INAV_SET_MISC                      0x2004
#define MSP2_INAV_BATTERY_CONFIG                0x2005
#define MSP2_INAV_SET_BATTERY_CONFIG            0x2006
#define MSP2_INAV_RATE_PROFILE                  0x2007
#define MSP2_INAV_SET_RATE_PROFILE              0x2008
#define MSP2_INAV_AIR_SPEED                     0x2009
#define MSP2_INAV_OUTPUT_MAPPING                0x200A
#define MSP2_INAV_MC_BRAKING                    0x200B
#define MSP2_INAV_SET_MC_BRAKING                0x200C
#define MSP2_INAV_OUTPUT_MAPPING_EXT            0x200D // Obsolete, replaced by MSP2_INAV_OUTPUT_MAPPING_EXT2
#define MSP2_INAV_TIMER_OUTPUT_MODE             0x200E
#define MSP2_INAV_SET_TIMER_OUTPUT_MODE         0x200F
#define MSP2_INAV_OUTPUT_MAPPING_EXT2           0x210D
#define MSP2_INAV_OUTPUT_ASSIGNMENT             0x210E  // Read finalized post-boot output assignments
#define MSP2_INAV_QUERY_OUTPUT_ASSIGNMENT       0x210F  // Preview assignments for proposed timer overrides

#define MSP2_INAV_MIXER                         0x2010
#define MSP2_INAV_SET_MIXER                     0x2011

#define MSP2_INAV_OSD_LAYOUTS                   0x2012
#define MSP2_INAV_OSD_SET_LAYOUT_ITEM           0x2013
#define MSP2_INAV_OSD_ALARMS                    0x2014
#define MSP2_INAV_OSD_SET_ALARMS                0x2015
#define MSP2_INAV_OSD_PREFERENCES               0x2016
#define MSP2_INAV_OSD_SET_PREFERENCES           0x2017

#define MSP2_INAV_OSD_UPDATE_POSITION           0x2118

#define MSP2_INAV_SELECT_BATTERY_PROFILE        0x2018

#define MSP2_INAV_DEBUG                         0x2019

#define MSP2_BLACKBOX_CONFIG                    0x201A
#define MSP2_SET_BLACKBOX_CONFIG                0x201B

#define MSP2_INAV_TEMP_SENSOR_CONFIG            0x201C
#define MSP2_INAV_SET_TEMP_SENSOR_CONFIG        0x201D
#define MSP2_INAV_TEMPERATURES                  0x201E

#define MSP_SIMULATOR							0x201F

#define MSP2_INAV_SERVO_MIXER                   0x2020
#define MSP2_INAV_SET_SERVO_MIXER               0x2021
#define MSP2_INAV_LOGIC_CONDITIONS              0x2022
#define MSP2_INAV_SET_LOGIC_CONDITIONS          0x2023
#define MSP2_INAV_GLOBAL_FUNCTIONS              0x2024
#define MSP2_INAV_SET_GLOBAL_FUNCTIONS          0x2025
#define MSP2_INAV_LOGIC_CONDITIONS_STATUS       0x2026
#define MSP2_INAV_GVAR_STATUS                   0x2027
#define MSP2_INAV_PROGRAMMING_PID               0x2028
#define MSP2_INAV_SET_PROGRAMMING_PID           0x2029
#define MSP2_INAV_PROGRAMMING_PID_STATUS        0x202A

#define MSP2_PID                                0x2030
#define MSP2_SET_PID                            0x2031

#define MSP2_INAV_OPFLOW_CALIBRATION            0x2032

#define MSP2_INAV_FWUPDT_PREPARE                0x2033
#define MSP2_INAV_FWUPDT_STORE                  0x2034
#define MSP2_INAV_FWUPDT_EXEC                   0x2035
#define MSP2_INAV_FWUPDT_ROLLBACK_PREPARE       0x2036
#define MSP2_INAV_FWUPDT_ROLLBACK_EXEC          0x2037

#define MSP2_INAV_SAFEHOME                      0x2038
#define MSP2_INAV_SET_SAFEHOME                  0x2039

#define MSP2_INAV_MISC2                         0x203A
#define MSP2_INAV_LOGIC_CONDITIONS_SINGLE       0x203B
#define MSP2_INAV_LOGIC_CONDITIONS_CONFIGURED   0x203C  // Returns 8-byte bitmask of non-default logic conditions

#define MSP2_INAV_ESC_RPM                       0x2040
#define MSP2_INAV_ESC_TELEM                     0x2041

#define MSP2_INAV_DRONECAN_NODES                0x2042
#define MSP2_INAV_DRONECAN_ASYNC_REQUEST        0x2043
#define MSP2_INAV_DRONECAN_ASYNC_RESULT         0x2044

#define MSP2_INAV_LED_STRIP_CONFIG_EX           0x2048
#define MSP2_INAV_SET_LED_STRIP_CONFIG_EX       0x2049

#define MSP2_INAV_FW_APPROACH                   0x204A
#define MSP2_INAV_SET_FW_APPROACH               0x204B

#define MSP2_INAV_GPS_UBLOX_COMMAND             0x2050

#define MSP2_INAV_RATE_DYNAMICS                 0x2060
#define MSP2_INAV_SET_RATE_DYNAMICS             0x2061

#define MSP2_INAV_EZ_TUNE                       0x2070
#define MSP2_INAV_EZ_TUNE_SET                   0x2071

#define MSP2_INAV_SELECT_MIXER_PROFILE          0x2080

#define MSP2_ADSB_VEHICLE_LIST                  0x2090
#define MSP2_ADSB_LIMITS                        0x2091
#define MSP2_ADSB_WARNING_VEHICLE_ICAO          0x2092
#define MSP2_ADSB_VEHICLE                       0x2093
#define MSP2_ADSB_VEHICLE_COUNT                 0x2094

#define MSP2_INAV_CUSTOM_OSD_ELEMENTS           0x2100
#define MSP2_INAV_CUSTOM_OSD_ELEMENT            0x2101
#define MSP2_INAV_SET_CUSTOM_OSD_ELEMENTS       0x2102

#define MSP2_INAV_GET_LINK_STATS                0x2103

#define MSP2_INAV_SERVO_CONFIG                  0x2200
#define MSP2_INAV_SET_SERVO_CONFIG              0x2201

#define MSP2_INAV_GEOZONE                       0x2210
#define MSP2_INAV_SET_GEOZONE                   0x2211
#define MSP2_INAV_GEOZONE_VERTEX                0x2212
#define MSP2_INAV_SET_GEOZONE_VERTEX            0x2213
#define MSP2_INAV_SET_GVAR                      0x2214

#define MSP2_INAV_SET_ALT_TARGET                0x2215
#define MSP2_INAV_FLIGHT_AXIS_ANGLE_OVERRIDE    0x2216
#define MSP2_INAV_FLIGHT_AXIS_RATE_OVERRIDE     0x2217
#define MSP2_INAV_SET_LOCAL_TARGET              0x2218
#define MSP2_INAV_LOCAL_TARGET                  0x2219
#define MSP2_INAV_SET_GLOBAL_TARGET             0x221A
#define MSP2_INAV_NAV_TARGET                    0x221B

#define MSP2_INAV_FULL_LOCAL_POSE               0x2220

#define MSP2_INAV_SET_WP_INDEX                  0x2221  //in message  jump to waypoint N during active WP mission; payload: U8 wp_index (0-based, relative to mission start)
#define MSP2_INAV_SET_CRUISE_HEADING            0x2223  //in message  set heading while in Cruise/Course Hold mode; payload: I32 heading_centidegrees (0-35999)
#define MSP2_INAV_ACTIVATE_LANDING              0x2224  //in message  land at the current position through the normal waypoint LAND path; payload: none
#define MSP2_INAV_ACTIVATE_RTH                  0x2225  //in message  trigger normal return-to-home mode; payload: none
#define MSP2_INAV_ARM_DISARM                    0x2227  //in message  set armed state; payload: U8 arm
#define MSP2_INAV_TIMESYNC                      0x2228  //out message local monotonic boot time in nanoseconds; payload: U64 time_ns

#define MSP2_INAV_SET_AUX_RC                    0x2230

#define MSP2_INAV_WIND                          0x2231

#define MSP2_INAV_MAG_UNALIGNED                 0x2232  //out message  compass reading with zero/gain calibration applied but no alignment rotation; payload: 3x I16 (X,Y,Z)

// 0x2232 was taken by MSP2_INAV_MAG_UNALIGNED upstream while this branch was
// out of tree, so these moved up rather than the other way round: a released
// command keeps its number, an unmerged one has no claim on it.
#define MSP2_INAV_ESC_SRXL2_STATUS              0x2233
#define MSP2_INAV_ESC_SRXL2_CALIBRATE           0x2234

#define MSP2_INAV_MAG_LEARN                     0x2235  //out message  in-flight compass offset learning: state of the current or last flight

// MassZero Thermal Camera. Payload layouts are documented in msp/msp_mztc.h.
#define MSP2_MZTC_CONFIG                        0x2240  //out message
#define MSP2_MZTC_STATUS                        0x2241  //out message
#define MSP2_SET_MZTC_CONFIG                    0x2242  //in message
#define MSP2_SET_MZTC_PRESET                    0x2243  //in message
#define MSP2_SET_MZTC_PALETTE                   0x2244  //in message
#define MSP2_SET_MZTC_ZOOM                      0x2245  //in message
#define MSP2_SET_MZTC_SHUTTER                   0x2246  //in message
#define MSP2_SET_MZTC_IMAGE_PARAMS              0x2247  //in message
#define MSP2_SET_MZTC_CORRECTION                0x2248  //in message
#define MSP2_SET_MZTC_VIGNETTING                0x2249  //in message
#define MSP2_INAV_SERIAL_PADS                   0x2236
#define MSP2_INAV_SET_SERIAL_PAD                0x2237

// 0x2238 and 0x2239 are taken on open branches
#define MSP2_INAV_MAG_CALIBRATION_STATUS        0x223A  //out message  guided compass calibration: phase, failure, sides asked and done, current side and its bins, residual
#define MSP2_INAV_MAG_CALIBRATION_CANCEL        0x223B  //in message   stop the guided compass calibration, the previous one stays; payload: none
