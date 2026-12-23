/* Bounded pending records, normally committed in one write every 10 seconds. */
#define HEF_PENDING_BYTES 65536u
static char journal_pending_data[HEF_PENDING_BYTES];
static unsigned journal_pending_bytes;
static unsigned journal_checkpoint_dirty;
static ULONGLONG journal_last_flush;
static int journal_flush_unlocked(void)
{
    if(!journal_path_ready)return 0;
    if(!journal_pending_bytes&&!journal_checkpoint_dirty)return 1;
    if(journal_pending_bytes){
        if(!journal_append(journal_pending_data,journal_pending_bytes)){journal_stats.storage=0;return 0;}
        journal_pending_bytes=0;
        journal_checkpoint_dirty=1;
    }
    if(!journal_save_state(&journal_last)){journal_stats.storage=0;return 0;}
    journal_checkpoint_dirty=0;journal_stats.pending=0;journal_stats.storage=1;
    journal_last_flush=GetTickCount64();
    hf->log(owner,"Sample batch committed serial=%llu balances=%u/%u/%u",
        (unsigned long long)journal_serial,journal_last.count[0],journal_last.count[1],journal_last.count[2]);
    return 1;
}
static int journal_flush(void)
{
    AcquireSRWLockExclusive(&journal_lock);
    int ok=journal_flush_unlocked();
    ReleaseSRWLockExclusive(&journal_lock);
    return ok;
}
static int journal_queue(const char *line,unsigned length)
{
    if(length>HEF_PENDING_BYTES-journal_pending_bytes){
        journal_io_error("pending journal full; edits blocked",journal_path,ERROR_BUFFER_OVERFLOW);
        journal_stats.startup=2;return 0;
    }
    memcpy(journal_pending_data+journal_pending_bytes,line,length);
    journal_pending_bytes+=length;++journal_stats.pending;
    return 1;
}
static void journal_shutdown(HfMod *mod,HfEvent event,void *user)
{
    /* May run under loader lock: do not call the game or wait on its thread. */
    if(!TryAcquireSRWLockExclusive(&journal_lock))return;
    journal_flush_unlocked();
    ReleaseSRWLockExclusive(&journal_lock);
}
