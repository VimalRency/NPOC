import ssl, socket, struct
CTX=ssl.create_default_context(cafile='cert.pem')
def command(cmd, token='', company='', admin='', bare=False):
    with socket.create_connection(('127.0.0.1',7443),timeout=10) as raw:
        with CTX.wrap_socket(raw,server_hostname='netcart.local') as s:
            def read(n):
                b=b''
                while len(b)<n:
                    p=s.recv(n-len(b))
                    if not p: raise EOFError('server disconnected')
                    b+=p
                return b
            def send(t):
                b=t.encode(); s.sendall(struct.pack('!I',len(b))+b)
                return read(struct.unpack('!I',read(4))[0]).decode()
            for prefix,value in [('V2 RESUME ',token),('V2 COMPANY ',company),('AUTH ',admin)]:
                if value and not send(prefix+value).startswith('OK'): return 'ERR authentication'
            return send(cmd if bare else 'V2 '+cmd)
