#!/usr/bin/env python3
"""Writes calibration_values.hpp from vehicle_calibration.json, which the safety core and the fault injector are built from, so that neither reads a file at run
time. Usage: generate_calibration.py          write the header
            generate_calibration.py --check  fail if the header does not match the table
Every parameter of the table must be known here, with its limits, and every one known here must be in the table."""
import json
import math
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
TABLE = HERE / "vehicle_calibration.json"
HEADER = HERE / "calibration_values.hpp"
STATUSES = ("measured", "guess")
TABLE_NAME = "steering.wheel_table"

# name: (C++ type, lowest, highest)
SCALARS = {
    "model.length_scale": ("float", 1.0, 100.0),
    "model.wheelbase_m": ("float", 0.05, 2.0),
    "model.track_width_m": ("float", 0.05, 2.0),
    "steering.rear_max_deg": ("float", 1.0, 45.0),
    "steering.response_s": ("float", 0.0, 1.0),
    "brake.full_decel_mps2": ("float", 1.0, 150.0),
    "speed.average_distance_m": ("float", 0.1, 10.0),
    "speed.average_max_s": ("float", 0.05, 2.0),
    "aeb.reaction_s": ("float", 0.0, 2.0),
    "aeb.margin_m": ("float", 0.0, 20.0),
    "aeb.confirm_samples": ("std::uint32_t", 1, 20),
    "aeb.clear_s": ("float", 0.0, 5.0),
    "aeb.brake_rise_pct_per_s": ("float", 10.0, 2000.0),
    "aeb.warn_share": ("float", 0.01, 1.0),
    "aeb.ease_share": ("float", 0.01, 1.0),
    "aeb.brake_share": ("float", 0.01, 1.0),
    "aeb.ease_down_per_s": ("float", 0.1, 20.0),
    "aeb.ease_up_per_s": ("float", 0.1, 20.0),
    "aeb.override_pump_pct": ("std::uint32_t", 10, 100),
    "aeb.override_tolerance_pct": ("std::uint32_t", 0, 15),
    "aeb.override_min_pct": ("std::uint32_t", 6, 60),
    "aeb.override_max_pct": ("std::uint32_t", 50, 95),
    "aeb.override_sequence_s": ("float", 0.5, 10.0),
    "aeb.override_s": ("float", 0.5, 30.0),
    "aeb.warn_lead_s": ("float", 0.8, 3.0),
    "cruise.min_kmh": ("std::uint32_t", 5, 60),
    "cruise.max_kmh": ("std::uint32_t", 30, 150),
    "cruise.suggest_max_kmh": ("std::uint32_t", 1, 30),
    "cruise.throttle_per_kmh": ("float", 0.1, 10.0),
    "cruise.kp": ("float", 0.0, 10.0),
    "cruise.ki": ("float", 0.0, 10.0),
    "cruise.rise_pct_per_s": ("float", 1.0, 200.0),
    "cruise.target_rate_kmhps": ("float", 0.2, 20.0),
    "cruise.reduce_max_pct": ("std::uint32_t", 0, 30),
    "cruise.follow_closing_pct": ("float", 1.0, 20.0),
    "cruise.follow_confirm_s": ("float", 0.0, 3.0),
    "cruise.follow_range_m": ("float", 5.0, 200.0),
    "cruise.follow_release_s": ("float", 0.5, 20.0),
    "cruise.slope_deg": ("float", 1.0, 20.0),
    "cruise.slope_confirm_s": ("float", 0.2, 10.0),
    "cruise.climb_rate_pct_per_s": ("float", 0.1, 10.0),
    "stability.grip_lat_max_mps2": ("float", 1.0, 200.0),
    "stability.min_speed_mps": ("float", 0.5, 50.0),
    "stability.accel_gate_mps2": ("float", 0.1, 100.0),
    "stability.accel_range_mps2": ("float", 10.0, 320.0),
    "stability.rate_range_radps": ("float", 0.5, 50.0),
    "stability.filter_s": ("float", 0.0, 1.0),
    "stability.ratio_on": ("float", 0.1, 1.0),
    "stability.ratio_off": ("float", 0.1, 1.0),
    "stability.ratio_high": ("float", 1.0, 5.0),
    "stability.angle_on_deg": ("float", 1.0, 60.0),
    "stability.angle_off_deg": ("float", 0.5, 60.0),
    "stability.rally_angle_on_deg": ("float", 1.0, 80.0),
    "stability.yaw_on_fraction": ("float", 0.01, 1.0),
    "stability.yaw_off_fraction": ("float", 0.01, 1.0),
    "stability.yaw_floor_radps": ("float", 0.01, 2.0),
    "stability.rally_yaw_factor": ("float", 1.0, 10.0),
    "stability.slip_rate_on_radps": ("float", 0.05, 10.0),
    "stability.confirm_s": ("float", 0.0, 1.0),
    "stability.dwell_s": ("float", 0.0, 5.0),
    "stability.kp": ("float", 0.0, 5.0),
    "stability.ki": ("float", 0.0, 10.0),
    "stability.kangle": ("float", 0.0, 5.0),
    "stability.kslip": ("float", 0.0, 5.0),
    "stability.rear_rate_radps": ("float", 0.1, 20.0),
    "stability.rear_return_radps": ("float", 0.1, 20.0),
    "stability.understeer_rear_deg": ("float", 0.0, 45.0),
    "stability.brake_gain_pct": ("float", 0.0, 1000.0),
    "stability.brake_max_pct": ("std::uint32_t", 0, 100),
    "stability.wheelspin_mps2": ("float", 1.0, 100.0),
    "stability.lock_decel_mps2": ("float", 5.0, 300.0),
    "stability.motion_max_age_ms": ("std::uint32_t", 50, 1000),
    "stability.frozen_samples": ("std::uint32_t", 3, 100),
    "stability.oscillation_reversals": ("std::uint32_t", 2, 50),
    "stability.oscillation_window_s": ("float", 0.2, 10.0),
    "stability.oscillation_hold_s": ("float", 0.5, 30.0),
}
# pairs that must be in this order (first below second)
ORDERED = (("cruise.min_kmh", "cruise.max_kmh"), ("stability.ratio_off", "stability.ratio_high"), ("stability.ratio_on", "stability.ratio_off"),
           ("stability.angle_off_deg", "stability.angle_on_deg"), ("stability.angle_on_deg", "stability.rally_angle_on_deg"),
           ("stability.yaw_off_fraction", "stability.yaw_on_fraction"), ("stability.accel_gate_mps2", "stability.accel_range_mps2"))


class CalibrationError(Exception):
    pass


def require(condition, message):
    if not condition:
        raise CalibrationError(message)


def number(value):
    return isinstance(value, (int, float)) and not isinstance(value, bool) and math.isfinite(value)


def check_table(points):
    require(isinstance(points, list) and 3 <= len(points) <= 32, f"{TABLE_NAME}: 3 to 32 points")
    require(all(isinstance(p, list) and len(p) == 2 and number(p[0]) and number(p[1]) for p in points), f"{TABLE_NAME}: points are [command, angle]")
    commands = [p[0] for p in points]
    angles = [p[1] for p in points]
    require(commands == sorted(set(commands)) and commands[0] == -100 and commands[-1] == 100, f"{TABLE_NAME}: commands rise from -100 to 100")
    require(angles == sorted(set(angles), reverse=True), f"{TABLE_NAME}: the angle falls as the command rises (command -100 is full left, angle positive left)")
    require(all(abs(a) <= 60.0 for a in angles), f"{TABLE_NAME}: angles within 60 degrees")
    require([0, 0] in points, f"{TABLE_NAME}: must contain [0, 0], the straight-ahead command")


def load(text):
    parameters = json.loads(text)["parameters"]
    expected = set(SCALARS) | {TABLE_NAME}
    require(set(parameters) == expected, f"unknown {sorted(set(parameters) - expected)}, missing {sorted(expected - set(parameters))}")
    for name, entry in parameters.items():
        require(entry.get("status") in STATUSES, f"{name}: status must be one of {STATUSES}")
        require(bool(entry.get("unit")) and bool(entry.get("how")), f"{name}: unit and how are required")
    for name, (kind, lowest, highest) in SCALARS.items():
        value = parameters[name]["value"]
        require(number(value) and lowest <= value <= highest, f"{name}: a number from {lowest} to {highest}, not {value!r}")
        require(kind == "float" or value == int(value), f"{name}: a whole number")
    for low, high in ORDERED:
        require(parameters[low]["value"] < parameters[high]["value"], f"{low} must be below {high}")
    check_table(parameters[TABLE_NAME]["value"])
    return parameters


def identifier(name):
    group, rest = name.split(".")
    return "k" + "".join(part.capitalize() for part in [group, *rest.split("_")])


def literal(kind, value):
    return f"{float(value)!r}F" if kind == "float" else f"{int(value)}U"


def render(parameters):
    points = parameters[TABLE_NAME]["value"]
    guesses = sum(1 for entry in parameters.values() if entry["status"] == "guess")
    scale = parameters["model.length_scale"]["value"]
    lines = [
        "/* GENERATED by generate_calibration.py from vehicle_calibration.json: do not edit; change the table and run the script.",
        " * Units are in the names. What the vehicle sends is already full-size, so the safety core uses these values as they are. */",
        "#ifndef SDV_CALIBRATION_VALUES_HPP",
        "#define SDV_CALIBRATION_VALUES_HPP",
        "#include <array>",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "namespace sdv::calibration {",
        "",
        f"constexpr std::uint32_t kParameterCount = {len(parameters)}U;",
        f"constexpr std::uint32_t kGuessCount = {guesses}U;   // parameters not measured yet",
        "",
        "/* The vehicle at full size: the model's measurements times the scale. */",
        f"constexpr float kVehicleWheelbaseM = {literal('float', round(parameters['model.wheelbase_m']['value'] * scale, 6))};",
        f"constexpr float kVehicleTrackWidthM = {literal('float', round(parameters['model.track_width_m']['value'] * scale, 6))};",
        "",
    ]
    for name, (kind, _, _) in SCALARS.items():
        entry = parameters[name]
        lines.append(f"constexpr {kind} {identifier(name)} = {literal(kind, entry['value'])};   // {entry['unit']}, {entry['status']}")
    lines += [
        "",
        "/* The vehicle's conversion: steering wheel position in percent of its travel (-100 full left) to the equivalent single-wheel front angle in degrees, positive",
        " * left. The safety core does not use it: the vehicle reports the angle it applied. */",
        "struct SteeringPoint {",
        "    float wheelPct;",
        "    float angleDeg;",
        "};",
        f"constexpr std::array<SteeringPoint, {len(points)}U> kSteeringWheelTable{{{{",
    ]
    lines += [f"    {{{literal('float', c)}, {literal('float', a)}}}," for c, a in points]
    lines += ["}};", "", "}  // namespace sdv::calibration", "#endif", ""]
    return "\n".join(lines)


def main(arguments):
    require(arguments in ([], ["--check"]), "usage: generate_calibration.py [--check]")
    text = render(load(TABLE.read_text(encoding="utf-8")))
    if arguments == ["--check"]:
        require(HEADER.exists() and HEADER.read_text(encoding="utf-8") == text, "calibration_values.hpp does not match vehicle_calibration.json: run generate_calibration.py")
        return
    HEADER.write_text(text, encoding="utf-8")
    print(f"wrote {HEADER.name}")


if __name__ == "__main__":
    try:
        main(sys.argv[1:])
    except (CalibrationError, KeyError, ValueError) as error:
        sys.exit(f"calibration: {error}")
