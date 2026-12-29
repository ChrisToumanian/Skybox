"""Exercise packaged props, emotes and power changes on a loopback-only server."""
from pathlib import Path
import shutil, socket, sys, tempfile, time
sys.path.insert(0, str(Path(__file__).resolve().parent))
from integration import host

def check(source):
    with tempfile.TemporaryDirectory() as scratch:
        root = Path(scratch)/'stage'
        shutil.copytree(source, root, ignore=shutil.ignore_patterns('worlds','cache','profile*','*.log'))
        with socket.socket() as sock:
            sock.bind(('127.0.0.1',0))
            port = sock.getsockname()[1]
        config = root/'world.yaml'
        config.write_text(config.read_text().replace('allow_teleport: false','allow_teleport: true')
                          .replace('bind: 0.0.0.0','bind: 127.0.0.1')
                          .replace('port: 25565',f'port: {port}'))
        assert 'bind: 127.0.0.1' in config.read_text() and f'port: {port}' in config.read_text()
        with host(root,port,'Guest',greeting="WELCOME_RELIEF2") as (a,b):
            props = {' '.join(row[9:]):slot for slot,row in a.assets.items() if int(row[2])>=26}
            print('Received',len(a.assets),'catalogue entries,',len(props),'interactive event items.')
            assert len(props)==20 and a.assets==b.assets, list(props)
            assert all(a.icons.get(s) and b.icons.get(s) for s in props.values())
            a.send('GO Cove')
            arrival=a.read('ARRIVE')
            b.send('GO Cove')
            assert b.read('ARRIVE')==arrival
            b.send('FLASH 0\nMOVE 1 0 0 0 0 0 0 0')
            b.read('POSE')
            for style in (1,2,3,0):
                a.send(f'DANCE {style}')
                for _ in range(20):
                    peer = b.read('VISITOR')
                    if peer[9]=='Scout' and len(peer)==14+int(bool(style)) and int(peer[-1])==style:
                        break
                else: raise AssertionError((style,peer))
            print('Both visitors agree on all three dances and stop.')
            states = {}
            for yaw,name in enumerate(('Show Console','Dancing Bear','Moving Spot')):
                time.sleep(.25)
                slot = props[name]
                a.send(f'ACT 0 {yaw*1.8} -0.77 {slot}\nPING')
                block = a.read('BLOCK')
                a.read('PONG')
                assert block==b.read('BLOCK') and int(block[12])==slot*2+(name=='Show Console'),block
                time.sleep(.25)
                a.send(f'POWER {block[1]} {a.aim_at(block)}\nPING')
                updated = a.read('BLOCK')
                a.read('PONG')
                assert updated==b.read('BLOCK') and int(updated[12])==int(block[12])^1,updated
                states[updated[1]]=updated[12]
                print('Replicated toggle:',name)
        with host(root,port,'Returning',greeting="WELCOME_RELIEF2") as (a,b):
            for client in (a,b):
                client.send('GO Cove')
                client.read('ARRIVE')
                assert {row[1]:row[12] for row in client.blocks if row[1] in states}==states
            print('All switched states persisted on restart.')
            # Place a truss, lift it to the upper stories, then pick it again
            # for a move, an invalid over-range drag and targeted deletion.
            slot=next(k for k,v in a.assets.items() if ' '.join(v[9:])=='Box Truss')
            time.sleep(.25)
            a.send(f'ACT 0 -1.3 -0.65 {slot}\nPING')
            part=a.read('BLOCK')
            a.read('PONG')
            assert part==b.read('BLOCK')
            def move(dx,dy):
                time.sleep(.25)
                a.send(f"EDIT {part[1]} {' '.join(part[2:11])} {dx} {dy} 0 .18 0 {a.aim_at(part)} 0")
            move(0,148)
            part=a.read('BLOCK')
            assert part==b.read('BLOCK')
            move(0,10)
            a.read('NOTE')
            move(.5,1)
            part=a.read('BLOCK')
            assert part==b.read('BLOCK')
            time.sleep(.25)
            a.send(f"ACT 1 {a.aim_at(part)} 0 TARGET {part[1]}")
            assert a.read('DELETE') == b.read('DELETE') == ['DELETE',part[1]]
            print('Long-range move, rotation, distance rejection and deletion passed.')
if __name__=='__main__':
    check(Path(sys.argv[1]).resolve())
