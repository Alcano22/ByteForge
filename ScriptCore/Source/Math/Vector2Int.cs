using System;

namespace ByteForge;

/// <summary>Integer 2D vector, used for tilemap cells. Lives only on the C# side.</summary>
public readonly record struct Vector2Int(int X, int Y)
{
    public static Vector2Int Zero  => new( 0,  0);
    public static Vector2Int One   => new( 1,  1);
    public static Vector2Int Up    => new( 0,  1);
    public static Vector2Int Down  => new( 0, -1);
    public static Vector2Int Left  => new(-1,  0);
    public static Vector2Int Right => new( 1,  0);

    public static Vector2Int operator +(Vector2Int a, Vector2Int b) => new(a.X + b.X, a.Y + b.Y);
    public static Vector2Int operator -(Vector2Int a, Vector2Int b) => new(a.X - b.X, a.Y - b.Y);
    public static Vector2Int operator *(Vector2Int a, int scale) => new(a.X * scale, a.Y * scale);

    public static implicit operator Vector2(Vector2Int value) => new(value.X, value.Y);

    /// <summary>Rounds each component down, so -0.5 becomes -1.</summary>
    public static Vector2Int FloorToInt(Vector2 value) =>
        new((int)MathF.Floor(value.X), (int)MathF.Floor(value.Y));

    public override string ToString() => $"({X}, {Y})";
}
