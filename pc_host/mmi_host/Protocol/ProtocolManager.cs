namespace mmi_host.Protocol;

public class ProtocolManager
{
    private readonly List<IProtocol> _protocols;
    private IProtocol _active;
    private readonly object _lock = new();

    public IProtocol Active
    {
        get { lock (_lock) return _active; }
    }

    public IReadOnlyList<IProtocol> List
    {
        get { lock (_lock) return _protocols.AsReadOnly(); }
    }

    public ProtocolManager()
    {
        _protocols = new List<IProtocol>
        {
            new MmiProtocol(),
            new RawProtocol()
        };
        _active = _protocols[0];
    }

    public bool Switch(string name)
    {
        lock (_lock)
        {
            var proto = _protocols.Find(p => p.Name == name);
            if (proto == null) return false;
            _active = proto;
            return true;
        }
    }

    public void Register(IProtocol proto)
    {
        lock (_lock) _protocols.Add(proto);
    }
}
