import os, pathlib, shutil, subprocess, tempfile
root=pathlib.Path(__file__).resolve().parent.parent
with tempfile.TemporaryDirectory() as d:
    for f in ('server','client','cert.pem','key.pem'): shutil.copy(root/f,d)
    shutil.copytree(root/'database',pathlib.Path(d)/'database')
    os.chdir(d)
    from tls_helper import command
    p=subprocess.Popen(['./server'],env={**os.environ,'NETCART_ADMIN':'CaseToken123'},stdout=subprocess.PIPE,text=True)
    try:
        assert 'listening' in p.stdout.readline()
        assert command('v2 pInG',bare=True)=='PONG'
        assert 'Fresh Bread' in command('sEaRcH bReAd')
        assert command('auth casetoken123',bare=True)=='ERR denied'
        assert command('auth CaseToken123',bare=True)=='OK admin'
        token=command('session').split()[1]
        assert command('aDd 1 1',token).startswith('OK')
        order=command('checkout demo',token).split()[2]
        assert 'confirmed' in command('pay '+order+' success',token)
        assert command('ship '+order+' packed',admin='CaseToken123').startswith('OK')
        assert command('product 1000 Mixed Case Name',company='company-demo-2026').startswith('OK')
        result=subprocess.run(['./client'],input='99\n1\n2\n3\nbReAd\n5\n1 1\n8\n10\ncod\nPiNg\nm\n0\n',text=True,capture_output=True,timeout=20)
        assert result.returncode==0,result.stderr
        for expected in ('Invalid menu option','Fresh Bread','OK cart updated','OK order','CONFIRMED','PONG','BYE'):
            assert expected in result.stdout,expected
        print('PASS: numbered menu, mixed-case commands and values, exact credentials, checkout, delivery and quit')
    finally: p.terminate();p.wait()
