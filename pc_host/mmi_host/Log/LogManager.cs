using mmi_host.Model;

namespace mmi_host.Log;

public class LogManager
{
    private readonly LinkedList<LogEntry> _entries = new();
    private readonly ReaderWriterLockSlim _lock = new();
    private readonly int _maxEntries;

    public int FrameTxCount;
    public int FrameRxCount;
    public int ErrorCount;

    public event Action<LogEntry>? OnNewEntry;

    public LogManager(int maxEntries = 5000)
    {
        _maxEntries = maxEntries;
    }

    public void Add(LogEntry entry)
    {
        _lock.EnterWriteLock();
        try
        {
            _entries.AddLast(entry);
            while (_entries.Count > _maxEntries)
                _entries.RemoveFirst();
        }
        finally { _lock.ExitWriteLock(); }

        OnNewEntry?.Invoke(entry);
    }

    public List<LogEntry> GetAll()
    {
        _lock.EnterReadLock();
        try { return _entries.ToList(); }
        finally { _lock.ExitReadLock(); }
    }

    public void Clear()
    {
        _lock.EnterWriteLock();
        try { _entries.Clear(); }
        finally { _lock.ExitWriteLock(); }

        FrameTxCount = FrameRxCount = ErrorCount = 0;
        OnNewEntry?.Invoke(new LogEntry
        {
            Time = DateTime.Now,
            Level = LogLevel.System,
            Decoded = "日志已清空"
        });
    }

    public void IncrementTx() => Interlocked.Increment(ref FrameTxCount);
    public void IncrementRx() => Interlocked.Increment(ref FrameRxCount);
    public void IncrementError() => Interlocked.Increment(ref ErrorCount);
}
