namespace ByteForge.Interop;

internal static unsafe partial class ScriptAPI
{
    private static uint s_BoxCollider2DExists;
    private static uint s_BoxCollider2DGetOffset;
    private static uint s_BoxCollider2DSetOffset;
    private static uint s_BoxCollider2DGetSize;
    private static uint s_BoxCollider2DSetSize;
    private static uint s_BoxCollider2DGetDensity;
    private static uint s_BoxCollider2DSetDensity;
    private static uint s_BoxCollider2DGetIsSensor;
    private static uint s_BoxCollider2DSetIsSensor;

    private static uint s_CircleCollider2DExists;
    private static uint s_CircleCollider2DGetOffset;
    private static uint s_CircleCollider2DSetOffset;
    private static uint s_CircleCollider2DGetRadius;
    private static uint s_CircleCollider2DSetRadius;
    private static uint s_CircleCollider2DGetDensity;
    private static uint s_CircleCollider2DSetDensity;
    private static uint s_CircleCollider2DGetIsSensor;
    private static uint s_CircleCollider2DSetIsSensor;

    private static uint s_BoxCollider3DExists;
    private static uint s_BoxCollider3DGetCenter;
    private static uint s_BoxCollider3DSetCenter;
    private static uint s_BoxCollider3DGetSize;
    private static uint s_BoxCollider3DSetSize;
    private static uint s_BoxCollider3DGetIsSensor;
    private static uint s_BoxCollider3DSetIsSensor;

    private static uint s_SphereCollider3DExists;
    private static uint s_SphereCollider3DGetCenter;
    private static uint s_SphereCollider3DSetCenter;
    private static uint s_SphereCollider3DGetRadius;
    private static uint s_SphereCollider3DSetRadius;
    private static uint s_SphereCollider3DGetIsSensor;
    private static uint s_SphereCollider3DSetIsSensor;

    private static uint s_CapsuleCollider3DExists;
    private static uint s_CapsuleCollider3DGetCenter;
    private static uint s_CapsuleCollider3DSetCenter;
    private static uint s_CapsuleCollider3DGetRadius;
    private static uint s_CapsuleCollider3DSetRadius;
    private static uint s_CapsuleCollider3DGetHeight;
    private static uint s_CapsuleCollider3DSetHeight;
    private static uint s_CapsuleCollider3DGetAxis;
    private static uint s_CapsuleCollider3DSetAxis;
    private static uint s_CapsuleCollider3DGetIsSensor;
    private static uint s_CapsuleCollider3DSetIsSensor;

    private static uint s_ConvexHullCollider3DExists;
    private static uint s_ConvexHullCollider3DGetMesh;
    private static uint s_ConvexHullCollider3DSetMesh;
    private static uint s_ConvexHullCollider3DGetIsSensor;
    private static uint s_ConvexHullCollider3DSetIsSensor;

    private static uint s_MeshCollider3DExists;
    private static uint s_MeshCollider3DGetMesh;
    private static uint s_MeshCollider3DSetMesh;
    private static uint s_MeshCollider3DGetIsSensor;
    private static uint s_MeshCollider3DSetIsSensor;

    private static void BindColliders(ref bool complete)
    {
        s_BoxCollider2DExists             = Resolve("BoxCollider2D.Exists",             "(Entity)->Bool",            ref complete);
        s_BoxCollider2DGetOffset          = Resolve("BoxCollider2D.GetOffset",          "(Entity)->Vector2",         ref complete);
        s_BoxCollider2DSetOffset          = Resolve("BoxCollider2D.SetOffset",          "(Entity,Vector2)->Void",    ref complete);
        s_BoxCollider2DGetSize            = Resolve("BoxCollider2D.GetSize",            "(Entity)->Vector2",         ref complete);
        s_BoxCollider2DSetSize            = Resolve("BoxCollider2D.SetSize",            "(Entity,Vector2)->Void",    ref complete);
        s_BoxCollider2DGetDensity         = Resolve("BoxCollider2D.GetDensity",         "(Entity)->Float",           ref complete);
        s_BoxCollider2DSetDensity         = Resolve("BoxCollider2D.SetDensity",         "(Entity,Float)->Void",      ref complete);
        s_BoxCollider2DGetIsSensor        = Resolve("BoxCollider2D.GetIsSensor",        "(Entity)->Bool",            ref complete);
        s_BoxCollider2DSetIsSensor        = Resolve("BoxCollider2D.SetIsSensor",        "(Entity,Bool)->Void",       ref complete);

        s_CircleCollider2DExists          = Resolve("CircleCollider2D.Exists",          "(Entity)->Bool",            ref complete);
        s_CircleCollider2DGetOffset       = Resolve("CircleCollider2D.GetOffset",       "(Entity)->Vector2",         ref complete);
        s_CircleCollider2DSetOffset       = Resolve("CircleCollider2D.SetOffset",       "(Entity,Vector2)->Void",    ref complete);
        s_CircleCollider2DGetRadius       = Resolve("CircleCollider2D.GetRadius",       "(Entity)->Float",           ref complete);
        s_CircleCollider2DSetRadius       = Resolve("CircleCollider2D.SetRadius",       "(Entity,Float)->Void",      ref complete);
        s_CircleCollider2DGetDensity      = Resolve("CircleCollider2D.GetDensity",      "(Entity)->Float",           ref complete);
        s_CircleCollider2DSetDensity      = Resolve("CircleCollider2D.SetDensity",      "(Entity,Float)->Void",      ref complete);
        s_CircleCollider2DGetIsSensor     = Resolve("CircleCollider2D.GetIsSensor",     "(Entity)->Bool",            ref complete);
        s_CircleCollider2DSetIsSensor     = Resolve("CircleCollider2D.SetIsSensor",     "(Entity,Bool)->Void",       ref complete);

        s_BoxCollider3DExists             = Resolve("BoxCollider3D.Exists",             "(Entity)->Bool",            ref complete);
        s_BoxCollider3DGetCenter          = Resolve("BoxCollider3D.GetCenter",          "(Entity)->Vector3",         ref complete);
        s_BoxCollider3DSetCenter          = Resolve("BoxCollider3D.SetCenter",          "(Entity,Vector3)->Void",    ref complete);
        s_BoxCollider3DGetSize            = Resolve("BoxCollider3D.GetSize",            "(Entity)->Vector3",         ref complete);
        s_BoxCollider3DSetSize            = Resolve("BoxCollider3D.SetSize",            "(Entity,Vector3)->Void",    ref complete);
        s_BoxCollider3DGetIsSensor        = Resolve("BoxCollider3D.GetIsSensor",        "(Entity)->Bool",            ref complete);
        s_BoxCollider3DSetIsSensor        = Resolve("BoxCollider3D.SetIsSensor",        "(Entity,Bool)->Void",       ref complete);

        s_SphereCollider3DExists          = Resolve("SphereCollider3D.Exists",          "(Entity)->Bool",            ref complete);
        s_SphereCollider3DGetCenter       = Resolve("SphereCollider3D.GetCenter",       "(Entity)->Vector3",         ref complete);
        s_SphereCollider3DSetCenter       = Resolve("SphereCollider3D.SetCenter",       "(Entity,Vector3)->Void",    ref complete);
        s_SphereCollider3DGetRadius       = Resolve("SphereCollider3D.GetRadius",       "(Entity)->Float",           ref complete);
        s_SphereCollider3DSetRadius       = Resolve("SphereCollider3D.SetRadius",       "(Entity,Float)->Void",      ref complete);
        s_SphereCollider3DGetIsSensor     = Resolve("SphereCollider3D.GetIsSensor",     "(Entity)->Bool",            ref complete);
        s_SphereCollider3DSetIsSensor     = Resolve("SphereCollider3D.SetIsSensor",     "(Entity,Bool)->Void",       ref complete);

        s_CapsuleCollider3DExists         = Resolve("CapsuleCollider3D.Exists",         "(Entity)->Bool",            ref complete);
        s_CapsuleCollider3DGetCenter      = Resolve("CapsuleCollider3D.GetCenter",      "(Entity)->Vector3",         ref complete);
        s_CapsuleCollider3DSetCenter      = Resolve("CapsuleCollider3D.SetCenter",      "(Entity,Vector3)->Void",    ref complete);
        s_CapsuleCollider3DGetRadius      = Resolve("CapsuleCollider3D.GetRadius",      "(Entity)->Float",           ref complete);
        s_CapsuleCollider3DSetRadius      = Resolve("CapsuleCollider3D.SetRadius",      "(Entity,Float)->Void",      ref complete);
        s_CapsuleCollider3DGetHeight      = Resolve("CapsuleCollider3D.GetHeight",      "(Entity)->Float",           ref complete);
        s_CapsuleCollider3DSetHeight      = Resolve("CapsuleCollider3D.SetHeight",      "(Entity,Float)->Void",      ref complete);
        s_CapsuleCollider3DGetAxis        = Resolve("CapsuleCollider3D.GetAxis",        "(Entity)->Int",             ref complete);
        s_CapsuleCollider3DSetAxis        = Resolve("CapsuleCollider3D.SetAxis",        "(Entity,Int)->Void",        ref complete);
        s_CapsuleCollider3DGetIsSensor    = Resolve("CapsuleCollider3D.GetIsSensor",    "(Entity)->Bool",            ref complete);
        s_CapsuleCollider3DSetIsSensor    = Resolve("CapsuleCollider3D.SetIsSensor",    "(Entity,Bool)->Void",       ref complete);

        s_ConvexHullCollider3DExists      = Resolve("ConvexHullCollider3D.Exists",      "(Entity)->Bool",            ref complete);
        s_ConvexHullCollider3DGetMesh     = Resolve("ConvexHullCollider3D.GetMesh",     "(Entity)->Asset:Mesh",      ref complete);
        s_ConvexHullCollider3DSetMesh     = Resolve("ConvexHullCollider3D.SetMesh",     "(Entity,Asset:Mesh)->Void", ref complete);
        s_ConvexHullCollider3DGetIsSensor = Resolve("ConvexHullCollider3D.GetIsSensor", "(Entity)->Bool",            ref complete);
        s_ConvexHullCollider3DSetIsSensor = Resolve("ConvexHullCollider3D.SetIsSensor", "(Entity,Bool)->Void",       ref complete);

        s_MeshCollider3DExists            = Resolve("MeshCollider3D.Exists",            "(Entity)->Bool",            ref complete);
        s_MeshCollider3DGetMesh           = Resolve("MeshCollider3D.GetMesh",           "(Entity)->Asset:Mesh",      ref complete);
        s_MeshCollider3DSetMesh           = Resolve("MeshCollider3D.SetMesh",           "(Entity,Asset:Mesh)->Void", ref complete);
        s_MeshCollider3DGetIsSensor       = Resolve("MeshCollider3D.GetIsSensor",       "(Entity)->Bool",            ref complete);
        s_MeshCollider3DSetIsSensor       = Resolve("MeshCollider3D.SetIsSensor",       "(Entity,Bool)->Void",       ref complete);
    }

    // BoxCollider2D

    public static bool BoxCollider2D_Exists(ulong entity) => GetBool(s_BoxCollider2DExists, entity);
    public static Vector2 BoxCollider2D_GetOffset(ulong entity) => GetVector2(s_BoxCollider2DGetOffset, entity);
    public static void BoxCollider2D_SetOffset(ulong entity, Vector2 value) => SetVector2(s_BoxCollider2DSetOffset, entity, value);
    public static Vector2 BoxCollider2D_GetSize(ulong entity) => GetVector2(s_BoxCollider2DGetSize, entity);
    public static void BoxCollider2D_SetSize(ulong entity, Vector2 value) => SetVector2(s_BoxCollider2DSetSize, entity, value);
    public static float BoxCollider2D_GetDensity(ulong entity) => GetFloat(s_BoxCollider2DGetDensity, entity);
    public static void BoxCollider2D_SetDensity(ulong entity, float value) => SetFloat(s_BoxCollider2DSetDensity, entity, value);
    public static bool BoxCollider2D_GetIsSensor(ulong entity) => GetBool(s_BoxCollider2DGetIsSensor, entity);
    public static void BoxCollider2D_SetIsSensor(ulong entity, bool value) => SetBool(s_BoxCollider2DSetIsSensor, entity, value);

    // CircleCollider2D

    public static bool CircleCollider2D_Exists(ulong entity) => GetBool(s_CircleCollider2DExists, entity);
    public static Vector2 CircleCollider2D_GetOffset(ulong entity) => GetVector2(s_CircleCollider2DGetOffset, entity);
    public static void CircleCollider2D_SetOffset(ulong entity, Vector2 value) => SetVector2(s_CircleCollider2DSetOffset, entity, value);
    public static float CircleCollider2D_GetRadius(ulong entity) => GetFloat(s_CircleCollider2DGetRadius, entity);
    public static void CircleCollider2D_SetRadius(ulong entity, float value) => SetFloat(s_CircleCollider2DSetRadius, entity, value);
    public static float CircleCollider2D_GetDensity(ulong entity) => GetFloat(s_CircleCollider2DGetDensity, entity);
    public static void CircleCollider2D_SetDensity(ulong entity, float value) => SetFloat(s_CircleCollider2DSetDensity, entity, value);
    public static bool CircleCollider2D_GetIsSensor(ulong entity) => GetBool(s_CircleCollider2DGetIsSensor, entity);
    public static void CircleCollider2D_SetIsSensor(ulong entity, bool value) => SetBool(s_CircleCollider2DSetIsSensor, entity, value);

    // BoxCollider3D

    public static bool BoxCollider3D_Exists(ulong entity) => GetBool(s_BoxCollider3DExists, entity);
    public static Vector3 BoxCollider3D_GetCenter(ulong entity) => GetVector3(s_BoxCollider3DGetCenter, entity);
    public static void BoxCollider3D_SetCenter(ulong entity, Vector3 value) => SetVector3(s_BoxCollider3DSetCenter, entity, value);
    public static Vector3 BoxCollider3D_GetSize(ulong entity) => GetVector3(s_BoxCollider3DGetSize, entity);
    public static void BoxCollider3D_SetSize(ulong entity, Vector3 value) => SetVector3(s_BoxCollider3DSetSize, entity, value);
    public static bool BoxCollider3D_GetIsSensor(ulong entity) => GetBool(s_BoxCollider3DGetIsSensor, entity);
    public static void BoxCollider3D_SetIsSensor(ulong entity, bool value) => SetBool(s_BoxCollider3DSetIsSensor, entity, value);

    // SphereCollider3D

    public static bool SphereCollider3D_Exists(ulong entity) => GetBool(s_SphereCollider3DExists, entity);
    public static Vector3 SphereCollider3D_GetCenter(ulong entity) => GetVector3(s_SphereCollider3DGetCenter, entity);
    public static void SphereCollider3D_SetCenter(ulong entity, Vector3 value) => SetVector3(s_SphereCollider3DSetCenter, entity, value);
    public static float SphereCollider3D_GetRadius(ulong entity) => GetFloat(s_SphereCollider3DGetRadius, entity);
    public static void SphereCollider3D_SetRadius(ulong entity, float value) => SetFloat(s_SphereCollider3DSetRadius, entity, value);
    public static bool SphereCollider3D_GetIsSensor(ulong entity) => GetBool(s_SphereCollider3DGetIsSensor, entity);
    public static void SphereCollider3D_SetIsSensor(ulong entity, bool value) => SetBool(s_SphereCollider3DSetIsSensor, entity, value);

    // CapsuleCollider3D

    public static bool CapsuleCollider3D_Exists(ulong entity) => GetBool(s_CapsuleCollider3DExists, entity);
    public static Vector3 CapsuleCollider3D_GetCenter(ulong entity) => GetVector3(s_CapsuleCollider3DGetCenter, entity);
    public static void CapsuleCollider3D_SetCenter(ulong entity, Vector3 value) => SetVector3(s_CapsuleCollider3DSetCenter, entity, value);
    public static float CapsuleCollider3D_GetRadius(ulong entity) => GetFloat(s_CapsuleCollider3DGetRadius, entity);
    public static void CapsuleCollider3D_SetRadius(ulong entity, float value) => SetFloat(s_CapsuleCollider3DSetRadius, entity, value);
    public static float CapsuleCollider3D_GetHeight(ulong entity) => GetFloat(s_CapsuleCollider3DGetHeight, entity);
    public static void CapsuleCollider3D_SetHeight(ulong entity, float value) => SetFloat(s_CapsuleCollider3DSetHeight, entity, value);
    public static int CapsuleCollider3D_GetAxis(ulong entity) => GetInt(s_CapsuleCollider3DGetAxis, entity);
    public static void CapsuleCollider3D_SetAxis(ulong entity, int value) => SetInt(s_CapsuleCollider3DSetAxis, entity, value);
    public static bool CapsuleCollider3D_GetIsSensor(ulong entity) => GetBool(s_CapsuleCollider3DGetIsSensor, entity);
    public static void CapsuleCollider3D_SetIsSensor(ulong entity, bool value) => SetBool(s_CapsuleCollider3DSetIsSensor, entity, value);

    // ConvexHullCollider3D

    public static bool ConvexHullCollider3D_Exists(ulong entity) => GetBool(s_ConvexHullCollider3DExists, entity);
    public static Mesh? ConvexHullCollider3D_GetMesh(ulong entity) => GetMesh(s_ConvexHullCollider3DGetMesh, entity);
    public static void ConvexHullCollider3D_SetMesh(ulong entity, Mesh? value) => SetMesh(s_ConvexHullCollider3DSetMesh, entity, value);
    public static bool ConvexHullCollider3D_GetIsSensor(ulong entity) => GetBool(s_ConvexHullCollider3DGetIsSensor, entity);
    public static void ConvexHullCollider3D_SetIsSensor(ulong entity, bool value) => SetBool(s_ConvexHullCollider3DSetIsSensor, entity, value);

    // MeshCollider3D

    public static bool MeshCollider3D_Exists(ulong entity) => GetBool(s_MeshCollider3DExists, entity);
    public static Mesh? MeshCollider3D_GetMesh(ulong entity) => GetMesh(s_MeshCollider3DGetMesh, entity);
    public static void MeshCollider3D_SetMesh(ulong entity, Mesh? value) => SetMesh(s_MeshCollider3DSetMesh, entity, value);
    public static bool MeshCollider3D_GetIsSensor(ulong entity) => GetBool(s_MeshCollider3DGetIsSensor, entity);
    public static void MeshCollider3D_SetIsSensor(ulong entity, bool value) => SetBool(s_MeshCollider3DSetIsSensor, entity, value);

    // Helpers

    private static bool GetBool(uint function, ulong entity) =>
        Call(function, new APIValue { Handle = entity }).Bool != 0;

    private static void SetBool(uint function, ulong entity, bool value) =>
        Call(function, new APIValue { Handle = entity }, new APIValue { Bool = (byte)(value ? 1 : 0) });

    private static int GetInt(uint function, ulong entity) =>
        Call(function, new APIValue { Handle = entity }).Int;

    private static void SetInt(uint function, ulong entity, int value) =>
        Call(function, new APIValue { Handle = entity }, new APIValue { Int = value });

    private static float GetFloat(uint function, ulong entity) =>
        Call(function, new APIValue { Handle = entity }).Float;

    private static void SetFloat(uint function, ulong entity, float value) =>
        Call(function, new APIValue { Handle = entity }, new APIValue { Float = value });

    private static Vector2 GetVector2(uint function, ulong entity) =>
        Call(function, new APIValue { Handle = entity }).Vector2;

    private static void SetVector2(uint function, ulong entity, Vector2 value) =>
        Call(function, new APIValue { Handle = entity }, new APIValue { Vector2 = value });

    private static Vector3 GetVector3(uint function, ulong entity) =>
        Call(function, new APIValue { Handle = entity }).Vector3;

    private static void SetVector3(uint function, ulong entity, Vector3 value) =>
        Call(function, new APIValue { Handle = entity }, new APIValue { Vector3 = value });

    private static Mesh? GetMesh(uint function, ulong entity)
    {
        ulong handle = Call(function, new APIValue { Handle = entity }).Handle;
        return handle != 0 ? new Mesh(handle) : null;
    }

    private static void SetMesh(uint function, ulong entity, Mesh? mesh) =>
        Call(function, new APIValue { Handle = entity },
             new APIValue { Handle = mesh?.Handle ?? 0, AssetType = (byte)AssetType.Mesh });
}
