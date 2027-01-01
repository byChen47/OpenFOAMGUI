import base64,sys
s=sys.stdin.read()
print(base64.b64encode(s.encode()).decode())
