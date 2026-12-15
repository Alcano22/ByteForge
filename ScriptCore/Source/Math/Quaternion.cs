using System;
using System.Runtime.InteropServices;

namespace ByteForge;

/// <summary>
/// A rotation as a unit quaternion. Crosses to the engine as a Vector4 in (x, y, z, w) order, do not add fields.
/// Euler angles are in degrees and follow the engine: X is applied first, then Y, then Z.
/// </summary>
[StructLayout(LayoutKind.Sequential)]
public struct Quaternion : IEquatable<Quaternion>
{
    public static Quaternion Identity => new(0f, 0f, 0f, 1f);

    public float X;
    public float Y;
    public float Z;
    public float W;

    public Quaternion(float x, float y, float z, float w)
    {
        X = x;
        Y = y;
        Z = z;
        W = w;
    }

    public readonly float Magnitude => Mathf.Sqrt(X * X + Y * Y + Z * Z + W * W);

    public readonly Quaternion Normalized
    {
        get
        {
            float magnitude = Magnitude;
            return magnitude > Mathf.NormalizeEpsilon
                ? new Quaternion(X / magnitude, Y / magnitude, Z / magnitude, W / magnitude)
                : Identity;
        }
    }

    /// <summary>The opposite rotation.</summary>
    public readonly Quaternion Inverse => new Quaternion(-X, -Y, -Z, W).Normalized;

    /// <summary>Euler angles in degrees; the inverse of Euler, matching glm::eulerAngles.</summary>
    public readonly Vector3 EulerAngles
    {
        get
        {
            float y = 2f * (Y * Z + W * X);
            float x = W * W - X * X - Y * Y + Z * Z;
            float pitch = MathF.Abs(x) < 1e-6f && MathF.Abs(y) < 1e-6f ? 2f * MathF.Atan2(X, W) : MathF.Atan2(y, x);
            float yaw = MathF.Asin(Mathf.Clamp(-2f * (X * Z - W * Y), -1f, 1f));
            float roll = MathF.Atan2(2f * (X * Y + W * Z), W * W + X * X - Y * Y - Z * Z);
            return new Vector3(pitch, yaw, roll) * Mathf.Rad2Deg;
        }
    }

    public static Quaternion AngleAxis(float degrees, Vector3 axis)
    {
        Vector3 unit = axis.Normalized;
        float half = degrees * Mathf.Deg2Rad * 0.5f;
        float sin = MathF.Sin(half);
        return new Quaternion(unit.X * sin, unit.Y * sin, unit.Z * sin, MathF.Cos(half));
    }

    public static Quaternion Euler(float x, float y, float z) => Euler(new Vector3(x, y, z));

    /// <summary>From Euler angles in degrees; the same formula as glm::quat(vec3), so scripts and engine agree.</summary>
    public static Quaternion Euler(Vector3 degrees)
    {
        Vector3 half = degrees * (Mathf.Deg2Rad * 0.5f);
        float cx = MathF.Cos(half.X), sx = MathF.Sin(half.X);
        float cy = MathF.Cos(half.Y), sy = MathF.Sin(half.Y);
        float cz = MathF.Cos(half.Z), sz = MathF.Sin(half.Z);

        return new Quaternion(
            sx * cy * cz - cx * sy * sz,
            cx * sy * cz + sx * cy * sz,
            cx * cy * sz - sx * sy * cz,
            cx * cy * cz + sx * sy * sz);
    }

    /// <summary>Turns the engine's forward (-Z) towards the direction, keeping Y as close to up as it can.</summary>
    public static Quaternion LookRotation(Vector3 forward, Vector3 up)
    {
        Vector3 back = (-forward).Normalized;
        if (back == Vector3.Zero)
            return Identity;

        Vector3 right = Vector3.Cross(up, back).Normalized;
        if (right == Vector3.Zero)
            right = Vector3.Cross(MathF.Abs(back.Y) < 0.99f ? Vector3.Up : Vector3.Right, back).Normalized;

        return FromBasis(right, Vector3.Cross(back, right), back);
    }

    public static Quaternion LookRotation(Vector3 forward) => LookRotation(forward, Vector3.Up);

    public static float Dot(Quaternion a, Quaternion b) => a.X * b.X + a.Y * b.Y + a.Z * b.Z + a.W * b.W;

    /// <summary>The angle between two rotations in degrees.</summary>
    public static float Angle(Quaternion a, Quaternion b) =>
        MathF.Acos(MathF.Min(MathF.Abs(Dot(a.Normalized, b.Normalized)), 1f)) * 2f * Mathf.Rad2Deg;

    /// <summary>Turns from a towards b at constant speed, t is clamped to [0, 1].</summary>
    public static Quaternion Slerp(Quaternion a, Quaternion b, float t)
    {
        t = Mathf.Clamp01(t);
        float cos = Dot(a, b);

        if (cos < 0f)
        {
            b = new Quaternion(-b.X, -b.Y, -b.Z, -b.W);
            cos = -cos;
        }

        if (cos > 0.9995f)
        {
            return new Quaternion(a.X + (b.X - a.X) * t, a.Y + (b.Y - a.Y) * t,
                                  a.Z + (b.Z - a.Z) * t, a.W + (b.W - a.W) * t).Normalized;
        }

        float angle = MathF.Acos(cos);
        float sin = MathF.Sin(angle);
        float weightA = MathF.Sin((1f - t) * angle) / sin;
        float weightB = MathF.Sin(t * angle) / sin;
        return new Quaternion(a.X * weightA + b.X * weightB, a.Y * weightA + b.Y * weightB,
                              a.Z * weightA + b.Z * weightB, a.W * weightA + b.W * weightB);
    }

    /// <summary>Applies b first, then a.</summary>
    public static Quaternion operator *(Quaternion a, Quaternion b) => new(
        a.W * b.X + a.X * b.W + a.Y * b.Z - a.Z * b.Y,
        a.W * b.Y - a.X * b.Z + a.Y * b.W + a.Z * b.X,
        a.W * b.Z + a.X * b.Y - a.Y * b.X + a.Z * b.W,
        a.W * b.W - a.X * b.X - a.Y * b.Y - a.Z * b.Z);

    /// <summary>Rotates the vector.</summary>
    public static Vector3 operator *(Quaternion rotation, Vector3 vector)
    {
        var axis = new Vector3(rotation.X, rotation.Y, rotation.Z);
        Vector3 twice = 2f * Vector3.Cross(axis, vector);
        return vector + rotation.W * twice + Vector3.Cross(axis, twice);
    }

    public static bool operator ==(Quaternion left, Quaternion right) => left.Equals(right);
    public static bool operator !=(Quaternion left, Quaternion right) => !left.Equals(right);

    public readonly bool Equals(Quaternion other) => X == other.X && Y == other.Y && Z == other.Z && W == other.W;
    public override readonly bool Equals(object? obj) => obj is Quaternion other && Equals(other);
    public override readonly int GetHashCode() => HashCode.Combine(X, Y, Z, W);
    public override readonly string ToString() => FormattableString.Invariant($"({X}, {Y}, {Z}, {W})");

    private static Quaternion FromBasis(Vector3 x, Vector3 y, Vector3 z)
    {
        float trace = x.X + y.Y + z.Z;
        if (trace > 0f)
        {
            float s = MathF.Sqrt(trace + 1f) * 2f;
            return new Quaternion((y.Z - z.Y) / s, (z.X - x.Z) / s, (x.Y - y.X) / s, 0.25f * s);
        }
        if (x.X > y.Y && x.X > z.Z)
        {
            float s = MathF.Sqrt(1f + x.X - y.Y - z.Z) * 2f;
            return new Quaternion(0.25f * s, (y.X + x.Y) / s, (z.X + x.Z) / s, (y.Z - z.Y) / s);
        }
        if (y.Y > z.Z)
        {
            float s = MathF.Sqrt(1f + y.Y - x.X - z.Z) * 2f;
            return new Quaternion((y.X + x.Y) / s, 0.25f * s, (z.Y + y.Z) / s, (z.X - x.Z) / s);
        }
        float last = MathF.Sqrt(1f + z.Z - x.X - y.Y) * 2f;
        return new Quaternion((z.X + x.Z) / last, (z.Y + y.Z) / last, 0.25f * last, (x.Y - y.X) / last);
    }
}
