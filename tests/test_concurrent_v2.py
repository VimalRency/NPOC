"""Competing customers, cancellation, history and restart persistence."""
import os, pathlib, shutil, subprocess, tempfile
from concurrent.futures import ThreadPoolExecutor
root = pathlib.Path(__file__).resolve().parent.parent
with tempfile.TemporaryDirectory() as directory:
    for name in ('server', 'cert.pem', 'key.pem'):
        shutil.copy(root / name, directory)
    shutil.copytree(root / 'database', pathlib.Path(directory) / 'database')
    os.chdir(directory)
    from tls_helper import command
    def start():
        p = subprocess.Popen(['./server'], env={**os.environ, 'NETCART_ADMIN':'testpass123'}, stdout=subprocess.PIPE, text=True)
        assert 'listening' in p.stdout.readline()
        return p
    p = start()
    try:
        a,b = [command('SESSION').split()[1] for _ in range(2)]
        with ThreadPoolExecutor(2) as pool:
            results = list(pool.map(lambda token: command('ORDER 1 15 DEMO', token), (a,b)))
        assert sum(r.startswith('OK') for r in results)==1, results
        winner = next(i for i,r in enumerate(results) if r.startswith('OK'))
        token, other = (a,b) if winner==0 else (b,a)
        oid = results[winner].split()[2]
        assert command('CANCEL '+oid,other).startswith('ERR')
        assert 'released' in command('CANCEL '+oid,token)
        assert 'CANCELLED' in command('TRACK '+oid,token)
        assert 'CANCELLED' not in command('TRACK '+oid,other)
        assert command('ORDER 1 20 COD',other).startswith('OK')
        assert 'Fresh Bread' in command('RISK',admin='testpass123')
        p.terminate();p.wait();p=start()
        assert 'CANCELLED' in command('TRACK '+oid,token)
        assert command('ORDER 1 1 COD',token).startswith('ERR')
        print('PASS: concurrent V2 stock contention, ownership, cancellation, audit timeline, risk report, restart persistence')
    finally:
        p.terminate();p.wait()
