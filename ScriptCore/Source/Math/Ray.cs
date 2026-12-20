namespace ByteForge;

/// <summary>A line that starts at a point and goes on in one direction.</summary>
public readonly record struct Ray(Vector3 Origin, Vector3 Direction)
{
    public Vector3 GetPoint(float distance) => Origin + Direction * distance;
}
