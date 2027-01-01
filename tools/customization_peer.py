"""Reliable, bounded customization transport for the simulated test peer."""
import struct
import time
import car_spec as spec
import session_protocol as aux

class SpecTransfer:
    def __init__(self,peer,stream,data=None):
        self.peer,self.stream,self.data=peer,stream,data
        if data is not None:spec.validate(data)
        self.revision=1;self.sequence=1000;self.crc=spec.crc(data) if data else 0
        self.acked=set();self.manifest=False;self.committed=False;self.last_begin=-10.;self.last_send=-10.;self.cursor=0
        self.incoming=None;self.completed=None;self.received=None;self.generation=0
    def message(self,kind,data):
        self.sequence+=1
        return aux.Auxiliary(kind,self.peer,self.stream,self.sequence,data)
    def acknowledgement(self,revision,index,crc):return self.message(aux.SPEC_ACK,spec.ACK.pack(revision,index,crc))
    def receive(self,p):
        out=[]
        if p.kind==aux.SPEC_ACK:
            revision,index,crc=spec.ACK.unpack(p.data)
            if self.data is None or revision!=self.revision or crc!=self.crc:return out
            if index==0xffffffff:self.manifest=True
            elif index==0xfffffffe:self.committed=True
            elif index<(len(self.data)+spec.CHUNK_BYTES-1)//spec.CHUNK_BYTES:self.acked.add(index)
        elif p.kind==aux.SPEC_BEGIN:
            car,n,crc,count,revision=spec.BEGIN.unpack(p.data)
            if not revision or not 0<car<=1000000 or not spec.BASE<=n<=spec.LIMIT or count!=(n+spec.CHUNK_BYTES-1)//spec.CHUNK_BYTES:return out
            identity=(p.stream,revision,crc)
            if self.completed==identity:
                return [self.acknowledgement(revision,0xffffffff,crc),self.acknowledgement(revision,0xfffffffe,crc)]
            if not self.incoming or self.incoming['identity']!=identity:
                self.incoming={'identity':identity,'car':car,'bytes':n,'count':count,'data':bytearray(n),'seen':set()}
            elif self.incoming['bytes']!=n:return out
            out.append(self.acknowledgement(revision,0xffffffff,crc))
        elif p.kind==aux.SPEC_CHUNK:
            revision,index,n,reserved=spec.CHUNK.unpack_from(p.data)
            if reserved or n!=len(p.data)-spec.CHUNK.size or not 0<n<=spec.CHUNK_BYTES:return out
            if self.completed and self.completed[:2]==(p.stream,revision):
                crc=self.completed[2]
                return [self.acknowledgement(revision,index,crc),self.acknowledgement(revision,0xfffffffe,crc)]
            state=self.incoming
            if not state or state['identity'][:2]!=(p.stream,revision) or index>=state['count']:return out
            start=index*spec.CHUNK_BYTES
            if n!=min(spec.CHUNK_BYTES,state['bytes']-start):return out
            state['data'][start:start+n]=p.data[spec.CHUNK.size:];state['seen'].add(index)
            crc=state['identity'][2];out.append(self.acknowledgement(revision,index,crc))
            if len(state['seen'])==state['count']:
                data=bytes(state['data'])
                try:car=spec.validate(data)
                except ValueError:return out
                if spec.crc(data)!=crc or car!=state['car']:return out
                self.received=data;self.completed=state['identity'];self.incoming=None;self.generation+=1
                out.append(self.acknowledgement(revision,0xfffffffe,crc))
        return out
    def tick(self,now=None):
        now=time.monotonic() if now is None else now;out=[]
        if not self.data or self.committed:return out
        count=(len(self.data)+spec.CHUNK_BYTES-1)//spec.CHUNK_BYTES
        if now-self.last_begin>=.5:
            out.append(self.message(aux.SPEC_BEGIN,spec.BEGIN.pack(spec.validate(self.data),len(self.data),self.crc,count,self.revision)))
            self.last_begin=now
        if self.manifest and now-self.last_send>=.04:
            self.last_send=now;sent=0
            for _ in range(count):
                index=self.cursor%count;self.cursor+=1
                if index in self.acked:continue
                start=index*spec.CHUNK_BYTES;part=self.data[start:start+spec.CHUNK_BYTES]
                out.append(self.message(aux.SPEC_CHUNK,spec.CHUNK.pack(self.revision,index,len(part),0)+part));sent+=1
                if sent==4:break
        return out
