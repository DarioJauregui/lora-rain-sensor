"""Compile actual sketch functions against deterministic radio/NVS adapters in Linux CI."""
from pathlib import Path
import re, subprocess, tempfile, sys
if sys.platform == "win32":
    raise SystemExit("Use Linux CI; no Windows test executables are generated.")
root=Path(__file__).resolve().parents[1]
tx=(root/"Emisor/Emisor.ino").read_text(encoding="utf-8")
rx=(root/"Receptor/Receptor.ino").read_text(encoding="utf-8")
core=(root/"libraries/RainLink/src/RainCore.h").read_text(encoding="utf-8")
mg=(root/"libraries/RainLink/src/Management.h").read_text(encoding="utf-8")
def function(source,name):
    match=re.search(r"^(?:bool|void|uint32_t|uint64_t|Operational|size_t|String|const char \*)\s*"+name+r"\([^\n]*?\)\s*\{",source,re.M)
    assert match,name
    pos=match.end();depth=1
    while depth:
        depth += (source[pos]=="{")-(source[pos]=="}");pos+=1
    body=source[match.start():pos]
    if name=="updateSensor":body=body.replace("bool immediate=false,bool report=true","bool immediate,bool report")
    return body
common_names=["localId","managementQueue","managementQueueReceiver","managementComplete","managementSnapshot","managementObserveState","managementProcess","managementTick"]
with tempfile.TemporaryDirectory() as temp:
    dest=Path(temp)
    (dest/"management_types.h").write_text(mg[mg.index("struct __attribute__"):mg.index("bool applyOperational")],encoding="utf-8")
    (dest/"mg_globals.h").write_text(mg[mg.index("bool applyOperational"):mg.index("uint32_t localId()")],encoding="utf-8")
    for name,source in [("tx",tx),("rx",rx)]:
        start=source.index("constexpr uint8_t")
        globals_text=source[start:source.index("void IRAM_ATTR onRadioReceive")]
        if name=="rx":globals_text+="\n"+re.search(r"struct __attribute__\(\(packed\)\) ReceiverSettings.*?;\};",source).group(0)+"\n"
        (dest/(name+"_globals.h")).write_text(globals_text,encoding="utf-8")
    tx_names=["wetNow","saveEvent","loadSettings","queueState","latchRainEvent","updateSensor","saveSensorMode","applyManualSelection","processReceived","serviceRadio","receiverConfigResult","getOperational","applyOperational"]
    rx_names=["setPhysicalCoil","serviceRelayLog","applyControl","saveReceiver","loadSettings","configureReceiver","managedReceiverConfig","localRelayTest","configWord","scheduleReply","serviceReply","sendChallenge","sendAck","processReceived","getOperational"]
    for name,source,names in [("tx",tx,tx_names),("rx",rx,rx_names),("mg",mg,common_names)]:
        (dest/(name+"_functions.h")).write_text("\n".join(function(source,n) for n in names),encoding="utf-8")
    (dest/"auth_functions.h").write_text("\n".join(function(core,n) for n in ["signFrame","validFrame"]),encoding="utf-8")
    storage_names=["coreLogPath","coreInitLog","coreLogEvent","corePrepareLog","coreLogBytes"]
    storage="\n".join(function(core,n) for n in storage_names)
    start=core.index('  web.on("/logs.csv",HTTP_GET,[](){')
    end=core.index('  web.on("/device"',start)
    handler=core[start:end].strip().replace('web.on("/logs.csv",HTTP_GET,[](){','void downloadLogs(){',1)
    assert handler.endswith('});');handler=handler[:-3]+'}'
    (dest/"storage_functions.h").write_text(storage+"\n"+handler,encoding="utf-8")
    for name in ["firmware","protocol","storage"]:
        binary=dest/(name+"-test")
        subprocess.run(["c++","-std=c++17","-Wall","-Wextra","-Werror","-Wno-misleading-indentation","-Wno-sign-compare","-Wno-address-of-packed-member","-fsanitize=undefined,address","-I",str(root/"libraries/RainLink/src"),"-I",str(root/"tests"),"-I",temp,str(root/("tests/"+name+"_test.cpp")),"-lmbedcrypto","-o",str(binary)],check=True)
        subprocess.run([str(binary)],check=True)
