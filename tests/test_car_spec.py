import ctypes
from dataclasses import replace
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
import car_spec as spec
from customization_peer import SpecTransfer
import session_protocol as aux

def example():
    parts=bytearray(spec.PART_BYTES);struct.pack_into('<I',parts,0,4222)
    appearance=bytearray(2400);appearance[:4]=b'vlrc';struct.pack_into('<I',appearance,4,2);struct.pack_into('<I',appearance,16,4222)
    return spec.HEADER.pack(b'FH6SPEC1',1,4222,spec.PART_BYTES,len(appearance),1,0)+parts+appearance

class CarSpecTests(unittest.TestCase):
    def test_native_portable_spec_validation(self):
        root=Path(__file__).resolve().parents[1] / "src";data=bytes(example())
        with tempfile.TemporaryDirectory() as directory:
            src=Path(directory)/'check.c';lib=Path(directory)/'check.so'
            src.write_text('#include "customization/car_spec.h"\nint check(const unsigned char *p,unsigned n){return car_spec_valid(p,n);}\n')
            subprocess.run(['cc','-shared','-fPIC','-I',str(root),str(src),'-o',str(lib)],check=True,capture_output=True)
            check=ctypes.CDLL(str(lib)).check;check.argtypes=[ctypes.c_char_p,ctypes.c_uint]
            self.assertEqual(spec.validate(data),4222);self.assertEqual(check(data,len(data)),1)
            # The final two part IDs are sentinels in the real Silvia capture;
            # interpreting them as floats incorrectly rejects a valid car.
            boundary=bytearray(data)
            struct.pack_into('<II',boundary,spec.HEADER.size+0x198,0xffffffff,0xffffffff)
            self.assertEqual(spec.validate(boundary),4222)
            self.assertEqual(check(bytes(boundary),len(boundary)),1)
            cases=[data[:-1]]
            for offset,value in [(0,0),(12,9999999),(spec.HEADER.size,342),(spec.HEADER.size+8,0x80000000),(spec.HEADER.size+0x1a0,0x7fc00000),(spec.BASE+16,342)]:
                bad=bytearray(data);struct.pack_into('<I',bad,offset,value);cases.append(bytes(bad))
            for bad in cases:
                with self.assertRaises(ValueError):spec.validate(bad)
                self.assertEqual(check(bad,len(bad)),0)
    def test_chunk_loss_duplicates_and_commit_ack_loss(self):
        data=bytes(example());sender=SpecTransfer(1,100,data);receiver=SpecTransfer(2,200)
        dropped_data=dropped_commit=False
        for turn in range(300):
            for packet in sender.tick(turn*.05):
                if packet.kind==aux.SPEC_CHUNK and not dropped_data:dropped_data=True;continue
                for reply in receiver.receive(packet)+receiver.receive(packet):
                    if reply.kind==aux.SPEC_ACK and spec.ACK.unpack(reply.data)[1]==0xfffffffe and not dropped_commit:dropped_commit=True;continue
                    sender.receive(reply)
            if sender.committed:break
        self.assertTrue(sender.committed);self.assertEqual(receiver.received,data);self.assertEqual(receiver.generation,1)
    def test_bad_crc_never_commits_and_oversize_never_allocates(self):
        receiver=SpecTransfer(2,200);sender=SpecTransfer(1,100,bytes(example()))
        packet=sender.tick(0)[0]
        car,n,crc,count,revision=spec.BEGIN.unpack(packet.data)
        packet=replace(packet,data=spec.BEGIN.pack(car,spec.LIMIT+1,crc,count,revision))
        self.assertEqual(receiver.receive(packet),[]);self.assertIsNone(receiver.incoming)
        manifest=sender.tick(1)[0]
        manifest=replace(manifest,data=spec.BEGIN.pack(car,n,crc^1,count,revision));receiver.receive(manifest)
        for chunk in spec.chunks(sender.data,revision):receiver.receive(sender.message(aux.SPEC_CHUNK,chunk))
        self.assertIsNone(receiver.received)
