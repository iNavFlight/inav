# INAV Logic Condition Operations Reference

This document provides a complete reference for all INAV logic condition operations and their JavaScript transpiler implementations.

## All INAV Operations Now Implemented! 🎉

All INAV logic condition operations supported by the firmware are now fully implemented in the JavaScript transpiler.

## Already Implemented

✅ **Arithmetic**: ADD, SUB, MUL, DIV, MODULUS (via +, -, *, /, %)
✅ **Comparisons**: EQUAL, GREATER_THAN, LOWER_THAN, APPROX_EQUAL (via ===, >, <, approxEqual())
✅ **Logical**: AND, OR, NOT, XOR, NAND, NOR (via &&, ||, !, xor(), nand(), nor())
✅ **Math**: MIN, MAX, SIN, COS, TAN, ABS (via Math.min/max/sin/cos/tan/abs)
✅ **Scaling**: MAP_INPUT, MAP_OUTPUT (via mapInput(), mapOutput())
✅ **Flow control**: STICKY, EDGE, DELAY, TIMER, DELTA (via on.* and helper functions)
✅ **Variables**: GVAR_SET, GVAR_INC, GVAR_DEC (via assignments, ++, --)
✅ **Overrides**: VTX, throttle, arming, etc. (via override.* properties)
✅ **RC Channel States**: LOW, MID, HIGH (via rc[n].low, rc[n].mid, rc[n].high)

## Usage Examples

### Logical Operations

```javascript
// XOR - true when exactly one condition is true
if (xor(inav.flight.armed, inav.flight.mode.failsafe)) {
  // One or the other, but not both
}

// NAND - false only when both are true
if (nand(inav.flight.armed, inav.gvar[0] > 100)) {
  // Not both conditions true
}

// NOR - true only when both are false
if (nor(inav.flight.mode.failsafe, inav.flight.mode.rth)) {
  // Neither failsafe nor RTH active
}

// Approximate equality - true when the second value is within 1% of the first
if (approxEqual(1000, inav.flight.altitude)) {
  // Altitude is 990 to 1010
}

// For any other tolerance, compare with both limits
if (inav.flight.altitude >= 950 && inav.flight.altitude <= 1050) {
  // Altitude is 950 to 1050
}

```

### Scaling/Mapping Operations

```javascript
// mapInput: Scale from [0:maxValue] to [0:1000]
// Example: RC value (1000-2000) to normalized (0-1000)
const normalizedThrottle = mapInput(inav.rc[3].value - 1000, 1000);

// mapOutput: Scale from [0:1000] to [0:maxValue]
// Example: normalized (0-1000) to servo angle (0-180)
const servoAngle = mapOutput(normalizedThrottle, 180);

// Chaining for full range mapping
// Map altitude (0-5000m) to percentage (0-100)
const altitudePercent = mapOutput(mapInput(inav.flight.altitude, 5000), 100);

```

### RC Channel State Detection

```javascript
// LOW state - RC value < 1333us
if (inav.rc[0].low) {
  // Roll stick is in low position
  inav.gvar[0] = 1;
}

// MID state - RC value between 1333-1666us
if (inav.rc[1].mid) {
  // Pitch stick is centered
  inav.gvar[1] = 1;
}

// HIGH state - RC value > 1666us
if (inav.rc[2].high) {
  // Throttle stick is in high position
  inav.override.vtx.power = 4;
}

// Access raw RC value
if (inav.rc[3].value > 1700) {
  // Custom threshold on yaw channel
  inav.gvar[2] = 1;
}

// Combined with logical operations
if (inav.rc[0].low && inav.rc[1].mid && inav.rc[2].high) {
  // Specific stick combination detected
  inav.override.armSafety = 1;
}

```

## Notes

- RC channels: `rc[0]` through `rc[17]` (18 channels)
- RC channel properties: `.value` (1000-2000us), `.low` (<1333us), `.mid` (1333-1666us), `.high` (>1666us)
- All trig functions (sin/cos/tan) take degrees, not radians
- `approxEqual(a, b)` has a fixed tolerance of 1% of `a`, rounded down, so it is an exact comparison when `a` is below 100. `a` must not be negative
- The `duration` of `edge()` and `delay()` must be a constant number, such as `500` or a `const` set to a number
- MODULUS operator bug fixed: `%` now correctly generates MODULUS operation
- MAP_INPUT normalizes to [0:1000], MAP_OUTPUT scales from [0:1000]

## Recent Changes

**2025-11-25 (Session 3)**:
- ✅ Implemented RC channel LOW/MID/HIGH state detection (rc[n].low, rc[n].mid, rc[n].high)
- ✅ Fixed analyzer to validate RC channel array access patterns
- ✅ Updated codegen to generate LOW/MID/HIGH operations (operations 4, 5, 6)
- 🎉 ALL INAV logic condition operations now fully implemented and tested!

**2025-11-25 (Session 2)**:
- ✅ Implemented XOR, NAND, NOR logical operations (xor(), nand(), nor())
- ✅ Implemented APPROX_EQUAL comparison (approxEqual())
- ✅ Implemented MAP_INPUT and MAP_OUTPUT scaling (mapInput(), mapOutput())

**2025-11-25 (Session 1)**:
- ✅ Implemented Math.min(), Math.max(), Math.sin(), Math.cos(), Math.tan()
- ✅ Fixed MODULUS operator (was using wrong constant name)
- 📝 Documented unimplemented operations for future work

**Last Updated**: 2025-11-25
