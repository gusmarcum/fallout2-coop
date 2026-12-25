"""Two players walk a mod's maps, in several lanes at once. WALK_GAME is the game folder (its copies are <folder>-w0...), WALK_MAPS the map list. usage: mod_walk.py <out> <lanes> <new|rest|name,name,...>"""
import json,os,subprocess,sys,threading
sys.stdout.reconfigure(errors='replace')
out,lanes,which=sys.argv[1],[int(x) for x in sys.argv[2].split(',')],sys.argv[3]
M=json.load(open(os.environ['WALK_MAPS'])); I=M['index']; new=[m for m in M['new']]
low={k.lower():v for k,v in I.items()}
ms=new if which=='new' else [m for m in M['all'] if m not in new] if which=='rest' else which.split(',')
os.makedirs(out,exist_ok=True)
T=os.path.join(os.path.dirname(os.path.abspath(__file__)),'client_screen_proof.py')
def go(n,k,part):
    G=os.environ['WALK_GAME']+'-w%d'%k; name='%s/lane%d.txt'%(out,k); open(name,'w').close(); port=int(os.environ.get('WALK_PORT','47271'))+10*k
    while part:
        e=dict(os.environ,PROBE_MAPS=','.join('%s:%s'%(m,low[m.lower()]) for m in part)); at=os.path.getsize(name)
        with open(name,'a') as f: subprocess.run([sys.executable,'-B','-u',T,'modwalk',G+'/port-server.exe',G+'/port-ce.exe',G,str(port),str(port+1),'--keep',out+'/shots'],env=e,stdout=f,stderr=f)
        # A fight nobody plays holds the party on its map: go on with a new server where it stopped.
        done={l[5:].split(':')[0] for l in open(name,'rb').read()[at:].decode('utf-8','replace').splitlines() if l[:5] in('PASS ','FAIL ')}
        left=[m for m in part if m not in done]
        if len(left)==len(part): break
        part=left
# The map numbered 0 is reached over the world map, where a fight can hold the party: last in its lane.
ths=[threading.Thread(target=go,args=(n,k,sorted(ms[n::len(lanes)],key=lambda m:low[m.lower()]==0))) for n,k in enumerate(lanes)]
[t.start() for t in ths]; [t.join() for t in ths]
L=[l for k in lanes for l in open('%s/lane%d.txt'%(out,k),encoding='utf-8',errors='replace')]
print(sum(l.startswith('PASS') for l in L),'pass',sum(l.startswith('FAIL') for l in L),'fail'); [print(l.strip()[:420]) for l in L if l.startswith('FAIL') or 'Error' in l]
