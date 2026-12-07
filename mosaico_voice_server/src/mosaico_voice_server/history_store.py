"""Durable transcript archive and bounded, independently resettable model context."""
from contextlib import contextmanager
from datetime import datetime, timezone
import json
from pathlib import Path
import sqlite3
import threading


def estimate_tokens(value):
    # Conservative heuristic, explicitly not provider/billing token accounting.
    return (len(json.dumps(value, ensure_ascii=False).encode('utf-8')) + 1) // 2


def now():
    return datetime.now(timezone.utc).isoformat(timespec='seconds')


class HistoryStore:
    def __init__(self, path, threshold=6000):
        self.path, self.threshold = str(path), threshold
        if self.path != ':memory:': Path(self.path).resolve().parent.mkdir(parents=True, exist_ok=True)
        self.db = sqlite3.connect(self.path, check_same_thread=False)
        self.db.row_factory = sqlite3.Row
        self.lock = threading.RLock()
        self.warning = None
        with self.transaction() as db:
            db.executescript('''
                PRAGMA journal_mode=WAL;
                CREATE TABLE IF NOT EXISTS turns (
                  id INTEGER PRIMARY KEY, turn_id TEXT UNIQUE, created_at TEXT, input_kind TEXT,
                  language TEXT, user TEXT, assistant TEXT, sources TEXT DEFAULT '[]',
                  outcome TEXT DEFAULT 'active', error TEXT, played_bytes INTEGER DEFAULT 0);
                CREATE TABLE IF NOT EXISTS calls (
                  id INTEGER PRIMARY KEY, call_key TEXT UNIQUE, turn_id TEXT, kind TEXT, created_at TEXT,
                  input_tokens INTEGER, cached_input_tokens INTEGER, output_tokens INTEGER);
                CREATE TABLE IF NOT EXISTS context (
                  id INTEGER PRIMARY KEY CHECK(id=1), cutoff INTEGER DEFAULT 0,
                  covered INTEGER DEFAULT 0, summary TEXT DEFAULT '', generation INTEGER DEFAULT 0);
                INSERT OR IGNORE INTO context(id) VALUES(1);
                CREATE TABLE IF NOT EXISTS events (
                  id INTEGER PRIMARY KEY, created_at TEXT, kind TEXT, generation INTEGER);
                CREATE INDEX IF NOT EXISTS calls_turn ON calls(turn_id);
            ''')

    @contextmanager
    def transaction(self):
        with self.lock, self.db:
            yield self.db

    def close(self):
        with self.lock: self.db.close()

    def recover(self):
        with self.transaction() as db:
            db.execute("UPDATE turns SET outcome='interrupted', error='SERVER_RESTART' WHERE outcome='active'")

    def start(self, turn_id, kind):
        with self.transaction() as db:
            db.execute('INSERT INTO turns(turn_id,created_at,input_kind) VALUES(?,?,?)', (turn_id, now(), kind))

    def user(self, turn_id, text, language):
        with self.transaction() as db:
            db.execute('UPDATE turns SET user=?,language=? WHERE turn_id=?', (text, language, turn_id))

    def usage(self, turn_id, kind, usage, call_id=None):
        usage = usage or {}
        values = [usage.get(k) for k in ('input_tokens', 'cached_input_tokens', 'output_tokens')]
        if any(v is not None and (type(v) is not int or v < 0) for v in values):
            values = [None]*3
        with self.transaction() as db:
            db.execute('INSERT OR IGNORE INTO calls(call_key,turn_id,kind,created_at,input_tokens,cached_input_tokens,output_tokens) VALUES(?,?,?,?,?,?,?)',
                       (call_id, turn_id, kind, now(), *values))

    def answer(self, turn_id, answer):
        with self.transaction() as db:
            db.execute('UPDATE turns SET assistant=?,sources=? WHERE turn_id=?',
                       (answer.answer_text, json.dumps(answer.sources, ensure_ascii=False), turn_id))
            self.usage(turn_id, 'weather_direct' if answer.provider=='weather_direct' else 'answer', answer.usage, answer.usage_call_id)

    def finish(self, turn_id, outcome, error=None, played_bytes=0):
        with self.transaction() as db:
            db.execute("UPDATE turns SET outcome=?,error=?,played_bytes=? WHERE turn_id=? AND outcome='active'",
                       (outcome, error, played_bytes, turn_id))

    def _active(self):
        with self.lock:
            state = dict(self.db.execute('SELECT * FROM context WHERE id=1').fetchone())
            rows = self.db.execute('SELECT id,user,assistant,created_at FROM turns WHERE id>? AND assistant IS NOT NULL ORDER BY id',
                                   (max(state['cutoff'], state['covered']),)).fetchall()
        pairs = [dict(user=r['user'], assistant=r['assistant'], timestamp=r['created_at']) for r in rows]
        return state, rows, pairs

    @staticmethod
    def _combine(summary, pairs):
        return ([{'summary': summary}] if summary else []) + pairs

    def _size(self, state):
        # Aggregate in SQLite, without loading a growing archive into the UI process.
        with self.lock:
            size = self.db.execute('''SELECT COALESCE(SUM(length(CAST(user AS BLOB))+
                length(CAST(assistant AS BLOB))+length(created_at)+60),0)
                FROM turns WHERE id>? AND assistant IS NOT NULL''',
                (max(state['cutoff'], state['covered']),)).fetchone()[0]
        return (size+1)//2 + (estimate_tokens([{'summary':state['summary']}]) if state['summary'] else 0)

    @staticmethod
    def _pair(row):
        return dict(user=row['user'], assistant=row['assistant'], timestamp=row['created_at'])

    async def context(self, provider):
        with self.lock:
            state = dict(self.db.execute('SELECT * FROM context WHERE id=1').fetchone())
        cutoff=max(state['cutoff'],state['covered'])
        if self._size(state) <= self.threshold:
            _, _, pairs = self._active()
            combined = self._combine(state['summary'], pairs)
            if estimate_tokens(combined) <= self.threshold: return combined
        with self.lock:
            recent_rows = list(reversed(self.db.execute('SELECT id,user,assistant,created_at FROM turns WHERE id>? AND assistant IS NOT NULL ORDER BY id DESC LIMIT 4', (cutoff,)).fetchall()))
            recent = [self._pair(r) for r in recent_rows]
            old, old_ids = [], []
            if recent_rows:
                cursor = self.db.execute('SELECT id,user,assistant,created_at FROM turns WHERE id>? AND id<? AND assistant IS NOT NULL ORDER BY id', (cutoff,recent_rows[0]['id']))
                for row in cursor:
                    candidate = old+[self._pair(row)]
                    if estimate_tokens(self._combine(state['summary'], candidate)) > self.threshold: break
                    old, old_ids = candidate, old_ids+[row['id']]
        try:
            if not old or not provider or not hasattr(provider, 'summarize'):
                raise ValueError('No compactor')
            answer = await provider.summarize(self._combine(state['summary'], old))
            self.usage(None, 'compaction', answer.usage, answer.usage_call_id)
            if not answer.answer_text.strip() or estimate_tokens(answer.answer_text) > min(1200, self.threshold//2):
                raise ValueError('Summary exceeds budget')
            with self.transaction() as db:
                changed = db.execute('UPDATE context SET summary=?,covered=? WHERE id=1 AND generation=?',
                    (answer.answer_text, old_ids[-1], state['generation'])).rowcount
                if not changed: raise ValueError('Context changed')
                db.execute('INSERT INTO events(created_at,kind,generation) VALUES(?,?,?)', (now(), 'compaction', state['generation']))
                remaining = db.execute('SELECT COUNT(*) FROM turns WHERE id>? AND id<? AND assistant IS NOT NULL', (old_ids[-1],recent_rows[0]['id'])).fetchone()[0]
            self.warning = 'COMPACTION_BACKLOG' if remaining else None
            combined = self._combine(answer.answer_text, recent)
        except Exception:
            self.warning = 'COMPACTION_FAILED'
            combined = self._combine(state['summary'], recent)
        # Preserve whole recent exchanges, never cut partial user facts silently.
        while estimate_tokens(combined) > self.threshold and len(combined) > 1:
            del combined[1 if 'summary' in combined[0] else 0]
        if estimate_tokens(combined) > self.threshold: return []
        return combined

    def reset(self):
        with self.transaction() as db:
            last = db.execute('SELECT COALESCE(MAX(id),0) FROM turns').fetchone()[0]
            db.execute("UPDATE context SET cutoff=?,covered=?,summary='',generation=generation+1 WHERE id=1", (last, last))
            generation = db.execute('SELECT generation FROM context WHERE id=1').fetchone()[0]
            db.execute('INSERT INTO events(created_at,kind,generation) VALUES(?,?,?)', (now(), 'reset', generation))
        self.warning = None

    def page(self, before=None, limit=30):
        with self.lock:
            rows = self.db.execute('SELECT * FROM turns WHERE id<? ORDER BY id DESC LIMIT ?', (before or 9223372036854775807, limit+1)).fetchall()
            items = []
            for row in rows[:limit]:
                item = dict(row)
                item['sources'] = json.loads(item['sources'])
                item['calls'] = [dict(r) for r in self.db.execute('SELECT * FROM calls WHERE turn_id=?', (item['turn_id'],))]
                items.append(item)
        return {'items': items, 'next_before': items[-1]['id'] if len(rows)>limit else None}

    def status(self):
        with self.lock:
            state = dict(self.db.execute('SELECT * FROM context WHERE id=1').fetchone())
        tokens = self._size(state)
        with self.lock:
            usage = dict(self.db.execute('SELECT SUM(input_tokens) input_tokens,SUM(cached_input_tokens) cached_input_tokens,SUM(output_tokens) output_tokens FROM calls').fetchone())
            unknown = self.db.execute('SELECT COUNT(*) FROM calls WHERE input_tokens IS NULL OR cached_input_tokens IS NULL OR output_tokens IS NULL').fetchone()[0]
            compactions = self.db.execute("SELECT COUNT(*) FROM events WHERE kind='compaction'").fetchone()[0]
            events = [dict(r) for r in self.db.execute('SELECT * FROM events ORDER BY id DESC LIMIT 20')]
        return dict(usage=usage, unknown_usage_calls=unknown, context_tokens_estimate=tokens,
                    context_threshold=self.threshold, context_percent=round(tokens/self.threshold*100,1),
                    context_warning=self.warning, compactions=compactions, summary=state['summary'],
                    generation=state['generation'], events=events)
