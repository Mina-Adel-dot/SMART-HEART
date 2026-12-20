export interface DeviceConfiguration {
  schemaVersion: 1;
  lighting: {
    mode: "preset" | "custom";
    preset: "ruby_red" | "rose" | "violet" | "warm_white";
    color: { red: number; green: number; blue: number };
    brightness: number;
    effect: "steady" | "breathing" | "pulse";
    periodMs: number;
  };
  ambient: {
    enabled: boolean;
    quietHours: {
      enabled: boolean;
      start: string;
      end: string;
    };
  };
  privacy: {
    pinEnabled: boolean;
    hideSecretMessagePreviews: boolean;
  };
}

export const DEFAULT_DEVICE_CONFIGURATION: DeviceConfiguration = {
  schemaVersion: 1,
  lighting: {
    mode: "preset",
    preset: "ruby_red",
    color: { red: 220, green: 12, blue: 48 },
    brightness: 70,
    effect: "breathing",
    periodMs: 2400,
  },
  ambient: {
    enabled: true,
    quietHours: { enabled: false, start: "22:00", end: "07:00" },
  },
  privacy: {
    pinEnabled: false,
    hideSecretMessagePreviews: true,
  },
};

const PRESETS = new Set(["ruby_red", "rose", "violet", "warm_white"]);
const EFFECTS = new Set(["steady", "breathing", "pulse"]);
const MODES = new Set(["preset", "custom"]);
const KEYS = (value: Record<string, unknown>, expected: string[]) =>
  Object.keys(value).length === expected.length &&
  expected.every((key) => Object.prototype.hasOwnProperty.call(value, key));
const isRecord = (value: unknown): value is Record<string, unknown> =>
  typeof value === "object" && value !== null && !Array.isArray(value);
const isIntegerIn = (value: unknown, min: number, max: number): value is number =>
  Number.isInteger(value) && (value as number) >= min && (value as number) <= max;
const isClockTime = (value: unknown): value is string =>
  typeof value === "string" && /^(?:[01]\\d|2[0-3]):[0-5]\\d$/.test(value);

export function validateDeviceConfiguration(value: unknown): value is DeviceConfiguration {
  if (!isRecord(value) || !KEYS(value, ["schemaVersion", "lighting", "ambient", "privacy"]) ||
      value.schemaVersion !== 1) return false;

  const lighting = value.lighting;
  if (!isRecord(lighting) ||
      !KEYS(lighting, ["mode", "preset", "color", "brightness", "effect", "periodMs"]) ||
      typeof lighting.mode !== "string" || !MODES.has(lighting.mode) ||
      typeof lighting.preset !== "string" || !PRESETS.has(lighting.preset) ||
      !isIntegerIn(lighting.brightness, 0, 100) ||
      typeof lighting.effect !== "string" || !EFFECTS.has(lighting.effect) ||
      !isIntegerIn(lighting.periodMs, 500, 10000) ||
      !isRecord(lighting.color) ||
      !KEYS(lighting.color, ["red", "green", "blue"]) ||
      !isIntegerIn(lighting.color.red, 0, 255) ||
      !isIntegerIn(lighting.color.green, 0, 255) ||
      !isIntegerIn(lighting.color.blue, 0, 255)) return false;

  const ambient = value.ambient;
  if (!isRecord(ambient) || !KEYS(ambient, ["enabled", "quietHours"]) ||
      typeof ambient.enabled !== "boolean" || !isRecord(ambient.quietHours) ||
      !KEYS(ambient.quietHours, ["enabled", "start", "end"]) ||
      typeof ambient.quietHours.enabled !== "boolean" ||
      !isClockTime(ambient.quietHours.start) ||
      !isClockTime(ambient.quietHours.end)) return false;

  const privacy = value.privacy;
  if (!isRecord(privacy) || !KEYS(privacy, ["pinEnabled", "hideSecretMessagePreviews"]) ||
      typeof privacy.pinEnabled !== "boolean" ||
      typeof privacy.hideSecretMessagePreviews !== "boolean") return false;

  return true;
}
