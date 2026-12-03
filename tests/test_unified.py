import os, pathlib, shutil, subprocess, tempfile, sqlite3
from concurrent.futures import ThreadPoolExecutor
root=pathlib.Path(__file__).resolve().parent.parent
with tempfile.TemporaryDirectory() as d:
    for f in ('server','cert.pem','key.pem'): shutil.copy(root/f,d)
    shutil.copytree(root/'database',pathlib.Path(d)/'database')
    os.chdir(d)
    from tls_helper import command
    p=subprocess.Popen(['./server'],env={**os.environ,'NETCART_ADMIN':'testpass123'},stdout=subprocess.PIPE,text=True)
    try:
        assert 'listening' in p.stdout.readline()
        a,b=[command('SESSION').split()[1] for _ in range(2)]
        assert 'Fresh Bread' in command('SEARCH Bread')
        assert command('LIST',bare=True)==command('LIST')
        assert command('PING',bare=True)=='PONG'
        assert command('ADD 1 2',a).startswith('OK')
        assert command('ADD 2 3',a).startswith('OK')
        assert command('UPDATE 2 2',a).startswith('OK')
        assert 'Fresh Bread|2|30' in command('CART',a)
        assert 'Fresh Bread' not in command('CART',b)
        r=command('CHECKOUT DEMO',a); assert '77800 PENDING' in r,r
        oid=r.split()[2]; assert 'confirmed' in command('PAY '+oid+' SUCCESS',a)
        assert command('CART',a).strip()=='OK'
        assert command('ADD 1 18',a).startswith('OK')
        assert command('ADD 2 1',a).startswith('OK')
        assert command('ADD 1 18',b).startswith('OK')
        assert command('CHECKOUT COD',b).startswith('OK')
        assert command('CHECKOUT COD',a).startswith('ERR')
        assert 'Fresh Bread' in command('CART',a)
        with sqlite3.connect('store.db') as db:
            assert db.execute('SELECT stock FROM batches WHERE id=2').fetchone()[0]==28
        assert command('REMOVE 1',a).startswith('OK')
        assert command('CLEAR',a).startswith('OK')
        print('PASS: unified cart, multi-product payment, isolation, atomic rollback, remove and clear')
    finally: p.terminate();p.wait()
