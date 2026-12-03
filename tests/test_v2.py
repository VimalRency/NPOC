import os, subprocess, tempfile, shutil, pathlib, sys
root=pathlib.Path(__file__).resolve().parent.parent
with tempfile.TemporaryDirectory() as d:
    for f in ('server','cert.pem','key.pem'):shutil.copy(root/f,d)
    os.chdir(d);sys.path.insert(0,str(root/'tests'));from tls_helper import command
    shutil.copytree(root/'database',pathlib.Path(d)/'database')
    p=subprocess.Popen(['./server'],env={**os.environ,'NETCART_ADMIN':'testpass123'},stdout=subprocess.PIPE,text=True)
    try:
        assert 'listening' in p.stdout.readline()
        t=command('SESSION').split()[1];assert 'Fresh Bread' in command('LIST')
        r=command('ORDER 2 2 DEMO',t);assert '7800 PENDING' in r,r
        oid=r.split()[2];assert 'confirmed' in command('PAY '+oid+' SUCCESS',t)
        assert command('PAY '+oid+' SUCCESS',t).startswith('ERR')
        assert command('SHIP '+oid+' PACKED',admin='testpass123').startswith('OK')
        r=command('ORDER 2 1 DEMO',t);oid=r.split()[2];assert 'released' in command('PAY '+oid+' FAIL',t)
        assert command('OFFER 3 30 5',company='company-demo-2026').startswith('OK')
        assert '|30|7000' in command('LIST')
        assert command('RECALL 2',company='company-demo-2026').startswith('OK')
        assert 'Fresh Bread' not in command('LIST')
        assert command('ORDER 2 1 COD',t).startswith('ERR')
        print('PASS: verified TLS, expiry discount, demo payment, duplicate rejection, failure release, company offer, recall, delivery transition')
    finally:p.terminate();p.wait()
