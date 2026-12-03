"""Regression: existing schema with legacy timestamp default, timeout and COD."""
import os, subprocess, tempfile, shutil, pathlib, sys, sqlite3
root=pathlib.Path(__file__).resolve().parent.parent
with tempfile.TemporaryDirectory() as d:
    for f in ('server','cert.pem','key.pem'): shutil.copy(root/f,d)
    shutil.copytree(root/'database',pathlib.Path(d)/'database')
    os.chdir(d); sys.path.insert(0,str(root/'tests'))
    from tls_helper import command
    with sqlite3.connect('store.db') as db:
        db.executescript((root/'database/schema.sql').read_text().replace("CAST(strftime('%s','now') AS INTEGER)", 'unixepoch()'))
    p=subprocess.Popen(['./server'],env={**os.environ,'NETCART_ADMIN':'testpass123'},stdout=subprocess.PIPE,text=True)
    try:
        assert 'listening' in p.stdout.readline()
        t=command('SESSION').split()[1]
        r=command('ORDER 2 2 DEMO',t); assert '7800 PENDING' in r,r
        oid=int(r.split()[2])
        with sqlite3.connect('store.db') as db:
            assert db.execute('SELECT stock FROM batches WHERE id=2').fetchone()[0]==28
            db.execute('UPDATE purchases SET created=0 WHERE id=?',(oid,))
        assert 'TIMEOUT' in command('ORDERS',t)
        with sqlite3.connect('store.db') as db:
            assert db.execute('SELECT stock FROM batches WHERE id=2').fetchone()[0]==30
        r=command('ORDER 1 1 COD',t); assert '35000 CONFIRMED' in r,r
        print('PASS: existing timestamp schema, reservation timeout, stock restoration, COD')
    finally: p.terminate(); p.wait()
