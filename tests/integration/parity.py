import subprocess, tempfile, pathlib, sys, json, struct
exe=str(pathlib.Path(sys.argv[1]).resolve())
with tempfile.TemporaryDirectory() as d:
 for name in ['geometry','orientation','snapshot','feedback']:
  def run(op,*args):
   return subprocess.check_output([exe,op,name+'.shoal',*map(str,args)])
  path=pathlib.Path(d)/'canonical.shoal'
  run('canonicalize','--out',path,'--force')
  frames=6001 if name=='geometry' else 65
  golden=run('trace','--frames',frames)
  assert golden==subprocess.check_output([exe,'trace',path,'--frames',str(frames)])
  for n in (1,17,63,64,65,127,256,511,1024):
   assert golden==run('trace','--frames',frames,'--chunk',n)
   if name=='feedback':
    wav=pathlib.Path(d)/'test.wav'
    run('render','--frames',65,'--chunk',n,'--out',wav,'--force')
    data=wav.read_bytes()
    assert len(data)==564 and struct.unpack_from('<128f',data,44)==(.001953125,)*128
    if n==1: reference=data
    assert data==reference
 base=json.loads(pathlib.Path("feedback.shoal").read_text())
 changed=json.loads(json.dumps(base))
 changed["instruments"][0]["expr"]="(out@1 0.03125)"
 base["extensions"]={"shoalReplay":{"rate":48000,"edits":[{"frame":16,"document":changed}]}}
 path.write_text(json.dumps(base))
 for n in (1,17,65):
  subprocess.check_call([exe,"render",path,"--frames","65","--chunk",str(n),"--out",wav,"--replay","--force"])
  data=wav.read_bytes()
  assert struct.unpack_from("<f",data,44+16*8)[0]==.001953125*(1+1/128)
  if n==1: reference=data
  assert data==reference
 for bad in ('{}','{"grid":1,"grid":2}', '[]', '{"version":2}'):
  path.write_text(bad)
  assert subprocess.run([exe,'validate',path],capture_output=True).returncode==3
 # Failure at the atomic replacement step must not disturb an existing target.
 target=pathlib.Path(d)/"existing.shoal"
 target.mkdir()
 marker=target/"original"
 marker.write_bytes(b"preserve")
 failure=subprocess.run([exe,"canonicalize","feedback.shoal","--out",target,"--force"],capture_output=True)
 assert marker.read_bytes()==b"preserve"
 assert failure.returncode==5,(failure.returncode,failure.stderr)
 assert not list(target.parent.glob("existing.shoal.tmp.*"))
 bad=json.loads(pathlib.Path("feedback.shoal").read_text())
 bad["instruments"][0]["expr"]="(out\n (mul 1))"
 path.write_text(json.dumps(bad))
 report=subprocess.run([exe,"validate",path,"--json"],capture_output=True)
 diagnostic=json.loads(report.stdout)
 assert report.returncode==3 and diagnostic["pointer"]=="/instruments/0/expr"
 assert diagnostic["code"]=="E_ARITY" and "line 2" in diagnostic["error"]
