namespace ByteForge;

public abstract class ScriptBehaviour : Component
{
    protected virtual void OnCreate() {}
    protected virtual void OnDestroy() {}

    protected virtual void OnEnable() {}
    protected virtual void OnDisable() {}

    protected virtual void OnUpdate(float deltaTime) {}
    protected virtual void OnFixedUpdate(float deltaTime) {}

    protected virtual void OnSensorEnter(Entity other) {}
    protected virtual void OnSensorExit(Entity other) {}
    protected virtual void OnCollisionEnter(Entity other) {}
    protected virtual void OnCollisionExit(Entity other) {}

    protected virtual void OnControllerHit(ControllerHit hit) {}

    protected virtual void OnClick() {}

    internal void InvokeCreate() => OnCreate();
    internal void InvokeDestroy() => OnDestroy();

    internal void InvokeEnable() => OnEnable();
    internal void InvokeDisable() => OnDisable();

    internal void InvokeUpdate(float deltaTime) => OnUpdate(deltaTime);
    internal void InvokeFixedUpdate(float deltaTime) => OnFixedUpdate(deltaTime);

    internal void InvokeContact(int contact, Entity other)
    {
        switch (contact)
        {
            case 0: OnSensorEnter(other);                               break;
            case 1: OnSensorExit(other);                                break;
            case 2: OnCollisionEnter(other);                            break;
            case 3: OnCollisionExit(other);                             break;
            case 4: OnControllerHit(ControllerHit.Read(Entity, other)); break;
        }
    }

    internal void InvokeUIEvent(int uiEvent)
    {
        switch (uiEvent)
        {
            case 0: OnClick(); break;
        }
    }
}
