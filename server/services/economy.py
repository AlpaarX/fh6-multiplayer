"""Server-owned economy. Only local administration may mint rewards/catalogues.

Player operations accept identifiers, never balances, reward amounts or prices.
Native saves are deliberately not an input to any of these tables.
"""
import hashlib
import json
import re
import sqlite3
from contextlib import contextmanager
from .migrations import initialize, enable_wal

MAX_CREDITS = 999_999_999
MAX_XP = 2_147_483_647


class EconomyError(ValueError):
    def __init__(self, code, message):
        super().__init__(message)
        self.code = code


def integer(value, minimum, maximum):
    if type(value) is not int or not minimum <= value <= maximum:
        raise EconomyError(400, 'Invalid integer')
    return value


def identifier(value, size=32):
    if not isinstance(value, str) or not re.fullmatch('[0-9a-f]{%d}' % size, value):
        raise EconomyError(400, 'Invalid identifier')
    return value


def canonical(value):
    return json.dumps(value, sort_keys=True, separators=(',', ':'), allow_nan=False)


def paint_value(kind, index):
    integer(kind, 0, 1)
    integer(index, 0, 65535)
    if kind == 0 and index != 0:
        raise EconomyError(400, 'Unspecified paint must have index zero')
    return kind, index


class EconomyStore:
    def __init__(self, path):
        self.path = str(path)
        initialize(self.path, 'economy')
        initialize(self.path, 'economy_paint')
        with self.connect() as db:
            enable_wal(db)

    @contextmanager
    def connect(self, write=False):
        db = sqlite3.connect(self.path, timeout=15)
        try:
            db.execute('PRAGMA foreign_keys=ON')
            if write:
                db.execute('BEGIN IMMEDIATE')
            with db:
                yield db
        finally:
            db.close()

    @staticmethod
    def account(db, room, player):
        identifier(room, 64)
        identifier(player, 64)
        db.execute('INSERT OR IGNORE INTO economy_accounts(room,player) VALUES(?,?)', (room, player))

    @staticmethod
    def state(db, room, player):
        revision, credits, xp = db.execute(
            'SELECT revision,credits,xp FROM economy_accounts WHERE room=? AND player=?',
            (room, player)).fetchone()
        cars = []
        for car, model, kind, index in db.execute('''SELECT c.car,c.model,p.kind,p.paint_index
                FROM economy_cars c LEFT JOIN economy_car_paint p
                ON p.room=c.room AND p.player=c.player AND p.car=c.car
                WHERE c.room=? AND c.player=? ORDER BY c.car''', (room, player)):
            row = {'id': car, 'model': model}
            if kind is not None:
                row.update(paint_kind=kind, paint_index=index)
            cars.append(row)
        return {'revision': revision, 'credits': credits, 'xp': xp, 'cars': cars}

    def load(self, room, player):
        with self.connect(write=True) as db:
            self.account(db, room, player)
            result = self.state(db, room, player)
            result['rewards'] = [row[0] for row in db.execute(
                'SELECT reward FROM economy_rewards WHERE room=? AND player=? AND claimed=0 ORDER BY reward',
                (room, player))]
            return result

    def catalog(self, room):
        identifier(room, 64)
        with self.connect() as db:
            return [{'model': model, 'price': price, 'version': version}
                    for model, price, version in db.execute(
                        'SELECT model,price,version FROM economy_catalog WHERE room=? AND enabled=1 ORDER BY model',
                        (room,))]

    def owned_car(self, room, player, model, instance=None):
        """Resolve an actual ledger instance; a native model/save grants nothing.

        A missing instance selects the first owned copy of that model. Explicit
        selection must belong to this exact account, namespace and model. The
        account revision and instance are read in one statement, without minting
        an account or changing its economy revision.
        """
        identifier(room, 64); identifier(player, 64)
        integer(model, 1, 2**32-1)
        if instance is not None:
            identifier(instance)
        with self.connect() as db:
            row = db.execute('''SELECT c.car,c.model,a.revision FROM economy_cars c
                JOIN economy_accounts a ON a.room=c.room AND a.player=c.player
                WHERE c.room=? AND c.player=? AND c.model=?
                AND (? IS NULL OR c.car=?) ORDER BY c.car LIMIT 1''',
                (room, player, model, instance, instance)).fetchone()
        if row is None:
            raise EconomyError(403, 'Car instance is not owned by this server account')
        return {'id': row[0], 'model': row[1], 'revision': row[2]}

    def garage_page(self,room,player,revision,cursor,paint=False):
        """One read transaction binds count/page/revision without creating assets."""
        from ..protocol.garage_protocol import PAGE,PAINT_PAGE,LIMIT
        page_size=PAINT_PAGE if paint else PAGE
        identifier(room,64);identifier(player,64)
        integer(cursor,0,LIMIT)
        if cursor%page_size or (revision is None and cursor):raise EconomyError(400,'Invalid garage cursor')
        if revision is not None:integer(revision,0,2**63-1)
        with self.connect() as db:
            db.execute('BEGIN')
            row=db.execute('SELECT revision FROM economy_accounts WHERE room=? AND player=?',(room,player)).fetchone()
            current=row[0] if row else 0
            total=db.execute('SELECT COUNT(*) FROM economy_cars WHERE room=? AND player=?',(room,player)).fetchone()[0]
            page={'revision':current,'cursor':cursor,'total':min(total,LIMIT),'status':0,'cars':[]}
            if total>LIMIT:page['status']=413
            elif revision is not None and revision!=current or cursor>total:page['status']=409
            elif revision is not None and cursor==0:page['status']=304
            else:
                if paint:
                    page['cars']=[{'id':car,'model':model,'paint_kind':kind,'paint_index':index}
                        for car,model,kind,index in db.execute('''SELECT c.car,c.model,COALESCE(p.kind,0),COALESCE(p.paint_index,0)
                        FROM economy_cars c LEFT JOIN economy_car_paint p
                        ON p.room=c.room AND p.player=c.player AND p.car=c.car
                        WHERE c.room=? AND c.player=? ORDER BY c.car LIMIT ? OFFSET ?''',
                        (room,player,page_size,cursor))]
                else:
                    page['cars']=[{'id':car,'model':model} for car,model in db.execute(
                        'SELECT car,model FROM economy_cars WHERE room=? AND player=? ORDER BY car LIMIT ? OFFSET ?',
                        (room,player,page_size,cursor))]
            return page

    def set_car_paint(self, room, player, car, kind, index, model=None):
        """Trusted local repair only; never an authenticated player operation."""
        identifier(room,64);identifier(player,64);identifier(car);paint_value(kind,index)
        if model is not None:integer(model,1,2**32-1)
        with self.connect(write=True) as db:
            row=db.execute('SELECT model FROM economy_cars WHERE room=? AND player=? AND car=?',(room,player,car)).fetchone()
            if row is None or model is not None and row[0]!=model:
                raise EconomyError(403,'Car instance/model is not owned by this server account')
            old=db.execute('SELECT kind,paint_index FROM economy_car_paint WHERE room=? AND player=? AND car=?',(room,player,car)).fetchone()
            if (old if old is not None else (0,0))!=(kind,index):
                revision=db.execute('SELECT revision FROM economy_accounts WHERE room=? AND player=?',(room,player)).fetchone()[0]
                integer(revision,0,2**63-2)
                db.execute('''INSERT INTO economy_car_paint(room,player,car,kind,paint_index) VALUES(?,?,?,?,?)
                    ON CONFLICT(room,player,car) DO UPDATE SET kind=excluded.kind,paint_index=excluded.paint_index''',(room,player,car,kind,index))
                db.execute('UPDATE economy_accounts SET revision=revision+1 WHERE room=? AND player=?',(room,player))
            return self.state(db,room,player)

    # Trusted local administration only; neither method is exposed over HTTP.
    def set_catalog(self, room, model, price, enabled=True):
        identifier(room, 64)
        integer(model, 1, 2**32 - 1)
        integer(price, 1, MAX_CREDITS)
        if type(enabled) is not bool:
            raise EconomyError(400, 'Invalid catalogue status')
        with self.connect(write=True) as db:
            db.execute('''INSERT INTO economy_catalog(room,model,price,version,enabled) VALUES(?,?,?,1,?)
                ON CONFLICT(room,model) DO UPDATE SET price=excluded.price,
                enabled=excluded.enabled,version=version+1''', (room, model, price, enabled))
            return db.execute('SELECT version FROM economy_catalog WHERE room=? AND model=?', (room, model)).fetchone()[0]

    def import_catalog(self, room, rows):
        """Insert a trusted local batch without overriding host administration.

        Validation completes before BEGIN. Existing prices, enabled status and
        versions remain untouched, and no player account/revision is changed.
        """
        from .catalogue import validate_rows
        identifier(room, 64)
        validated = validate_rows(rows)
        with self.connect(write=True) as db:
            before = db.total_changes
            db.executemany('''INSERT INTO economy_catalog(room,model,price,version,enabled)
                VALUES(?,?,?,1,1) ON CONFLICT(room,model) DO NOTHING''',
                [(room, row['model'], row['price']) for row in validated])
            inserted = db.total_changes - before
        return {'inserted': inserted, 'preserved': len(validated) - inserted}

    def issue_reward(self, room, player, reward, credits=0, xp=0, model=None):
        identifier(room, 64)
        identifier(player, 64)
        identifier(reward)
        integer(credits, 0, MAX_CREDITS)
        integer(xp, 0, MAX_XP)
        if model is not None:
            integer(model, 1, 2**32 - 1)
        if not credits and not xp and model is None:
            raise EconomyError(400, 'Empty reward')
        with self.connect(write=True) as db:
            old = db.execute('SELECT player,credits,xp,model FROM economy_rewards WHERE room=? AND reward=?',
                             (room, reward)).fetchone()
            if old:
                if old != (player, credits, xp, model):
                    raise EconomyError(409, 'Reward identifier already used')
                return reward
            self.account(db, room, player)
            db.execute('INSERT INTO economy_rewards(room,reward,player,credits,xp,model) VALUES(?,?,?,?,?,?)',
                       (room, reward, player, credits, xp, model))
            return reward

    def transact(self, room, player, operation, body):
        fields = {'buy': {'request', 'revision', 'model', 'catalog_version'},
                  'claim': {'request', 'revision', 'reward'}}
        if operation not in fields:
            raise EconomyError(403, 'Player administration is forbidden')
        paint_fields={'paint_kind','paint_index'}
        has_paint=operation=='buy' and type(body) is dict and set(body)==fields['buy']|paint_fields
        if type(body) is not dict or (set(body) != fields[operation] and not has_paint):
            raise EconomyError(400, 'Unexpected transaction fields')
        request = identifier(body['request'])
        revision = integer(body['revision'], 0, 2**63 - 2)
        if operation == 'buy':
            integer(body['model'], 1, 2**32 - 1)
            integer(body['catalog_version'], 1, 2**63 - 1)
            if has_paint:paint_value(body['paint_kind'],body['paint_index'])
        else:
            identifier(body['reward'])
        fingerprint = hashlib.sha256(canonical({'operation': operation, **body}).encode()).hexdigest()
        with self.connect(write=True) as db:
            self.account(db, room, player)
            previous = db.execute('SELECT fingerprint,response FROM economy_ledger WHERE room=? AND player=? AND request=?',
                                  (room, player, request)).fetchone()
            if previous:
                if previous[0] != fingerprint:
                    raise EconomyError(409, 'Request identifier already used')
                return json.loads(previous[1])
            state = self.state(db, room, player)
            if state['revision'] != revision:
                raise EconomyError(409, 'Stale economy revision; reload before retrying')
            credits_delta = xp_delta = 0
            model = None
            if operation == 'buy':
                entry = db.execute('SELECT price,version,enabled FROM economy_catalog WHERE room=? AND model=?',
                                   (room, body['model'])).fetchone()
                if not entry or not entry[2]:
                    raise EconomyError(403, 'Car is not available in the server catalogue')
                if entry[1] != body['catalog_version']:
                    raise EconomyError(409, 'Catalogue price changed; reload before buying')
                if state['credits'] < entry[0]:
                    raise EconomyError(409, 'Insufficient credits')
                credits_delta, model = -entry[0], body['model']
            else:
                reward = db.execute('SELECT credits,xp,model,claimed FROM economy_rewards WHERE room=? AND player=? AND reward=?',
                                    (room, player, body['reward'])).fetchone()
                if not reward:
                    raise EconomyError(403, 'Reward was not issued to this player by the host')
                if reward[3]:
                    raise EconomyError(409, 'Reward already claimed')
                credits_delta, xp_delta, model = reward[:3]
                db.execute('UPDATE economy_rewards SET claimed=1 WHERE room=? AND reward=?', (room, body['reward']))
            credits, xp = state['credits'] + credits_delta, state['xp'] + xp_delta
            if credits > MAX_CREDITS or xp > MAX_XP:
                raise EconomyError(409, 'Economy limit exceeded')
            if model is not None:
                car = hashlib.sha256((room + player + request).encode()).hexdigest()[:32]
                db.execute('INSERT INTO economy_cars(room,player,car,model,source) VALUES(?,?,?,?,?)',
                           (room, player, car, model, request))
                if has_paint:
                    db.execute('INSERT INTO economy_car_paint(room,player,car,kind,paint_index) VALUES(?,?,?,?,?)',
                               (room,player,car,body['paint_kind'],body['paint_index']))
            db.execute('UPDATE economy_accounts SET credits=?,xp=?,revision=revision+1 WHERE room=? AND player=?',
                       (credits, xp, room, player))
            result = self.state(db, room, player)
            db.execute('''INSERT INTO economy_ledger(room,player,request,fingerprint,operation,credits_delta,xp_delta,response)
                VALUES(?,?,?,?,?,?,?,?)''', (room, player, request, fingerprint, operation, credits_delta, xp_delta, canonical(result)))
            return result
