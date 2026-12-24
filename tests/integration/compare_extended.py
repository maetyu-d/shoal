from pathlib import Path
# Run with a checkout of SHLsp_extended at a0f0c62. Only compile the reviewed revision.
import hashlib, subprocess, sys, tempfile
root = Path(__file__).resolve().parents[2]
source = Path(sys.argv[1]) / "Source/AudioPreviewEngine.cpp"
if hashlib.sha256(source.read_bytes()).hexdigest() != "6fc99e61d023b7cae194755d12b0017b548dd90ebd32923566e33c4c81eb2719":
    sys.exit("Expected AudioPreviewEngine.cpp from a0f0c62")
s = source.read_text().splitlines(True)
tmp = tempfile.TemporaryDirectory()
folder = Path(tmp.name)

def lines(a,b):return ''.join(s[a-1:b])
(folder / 'compare.cpp').write_text('''#include <shoal/engine.hpp>
#include <iostream>
namespace ref {
'''+lines(16,68)+'''
double sampleRate=48000;
'''+lines(163,249)+lines(386,401)+lines(411,442)+lines(515,529)+lines(633,704)+'''
default:return {};
}}
Node val(float x){return {Op::number,x};}
Node stage(float level,float duration,std::string curve){return {Op::container,0,"",{val(level),val(duration),{Op::symbol,0,curve}}};}
void run(){
Node trigger{Op::horse,0,"",{val(80),val(40),val(64),val(64)}};
Node envelope{Op::envelopeGenerator,0,"",{trigger,stage(128,20,"logarithmic"),stage(64,80,"linear"),stage(0,520,"exponential")}};
Node root{Op::press,0,"",{trigger,val(10),val(80),val(40),envelope}};
shoal::Project p;shoal::Fish f;
shoal::Graph graph("(out (press (horse 80 40 64 64) 10 80 40 (shenv (gate) 128 20 2 64 80 0 0 520 1)))");
double worst=0,peak=0;
for(int i=0;i<96000;i++){
 f.gate=(i%40000)<12000;
 root.children[4].children[0].phase=f.gate?.5:0;
 auto sample=evaluate(root).left;
 float host=graph.process(48000,p,f,[](shoal::Id,std::string){return shoal::V{};}).l;
 worst=std::max(worst,std::abs(double(sample-host)));peak=std::max(peak,std::abs(double(host)));
}
std::cout<<"frames 96000 max abs diff "<<worst<<" peak "<<peak<<std::endl;
if(worst>1e-5||peak<.01)throw std::runtime_error("mismatch");
}}
int main(){ref::run();}
''')

subprocess.run(["c++", "-std=c++20", "-I", root / "include", folder / "compare.cpp",
                "-o", folder / "compare"],check=True)
subprocess.run([folder / "compare"],check=True)
