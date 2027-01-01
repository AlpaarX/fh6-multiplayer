import ctypes as C
import math
from pathlib import Path
import statistics
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
F = C.c_float
IDENTITY = (1.,0,0,0,0,1,0,0,0,0,1,0)


def basis(yaw):
    c,s=math.cos(yaw),math.sin(yaw)
    return (c,0,-s,0,0,1,0,0,s,0,c,0)


class SmoothingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        source=ROOT/'build/test_pose_smoothing.c'
        source.write_text('''#include <stdlib.h>
#include "../src/motion/pose_smoothing.h"
void *new_buffer(uint64_t frequency) { PoseBuffer *b=calloc(1,sizeof(*b));pose_buffer_init(b,frequency);return b; }
void free_buffer(void *b) { free(b); }
int push(void *b,uint64_t t,const float *p,const float *r) { return pose_buffer_push(b,t,p,r); }
int push_timed(void *b,uint64_t t,uint64_t source,const float *p,const float *r) { return pose_buffer_push_timed(b,t,source,p,r); }
int read_pose(void *b,uint64_t t,float *out) { PoseFrame f={0};return pose_buffer_frame(b,t,&f) && pose_frame_sample(&f,t,out,out+4); }
uint64_t resets(void *b) { return ((PoseBuffer *)b)->resets; }
int segment(uint64_t t,const float *p,const float *b0,const float *b1,float *out) {
 PoseFrame f={0};f.count=2;f.at[0]=100;f.at[1]=200;
 for(unsigned i=0;i<4;i++) { f.position[0][i]=p[i];f.position[1][i]=p[i+4]; }
 pose_quaternion_from_basis(b0,f.quaternion[0]);pose_quaternion_from_basis(b1,f.quaternion[1]);
 return pose_frame_sample(&f,t,out,out+4);
}
''')
        library=ROOT/'build/test_pose_smoothing.so'
        subprocess.run(['clang','-shared','-fPIC','-O2',str(source),'-o',str(library)],check=True)
        cls.lib=C.CDLL(str(library))
        cls.lib.new_buffer.argtypes=[C.c_uint64];cls.lib.new_buffer.restype=C.c_void_p
        cls.lib.free_buffer.argtypes=[C.c_void_p]
        cls.lib.push.argtypes=[C.c_void_p,C.c_uint64,C.POINTER(F),C.POINTER(F)]
        cls.lib.push_timed.argtypes=[C.c_void_p,C.c_uint64,C.c_uint64,C.POINTER(F),C.POINTER(F)]
        cls.lib.read_pose.argtypes=[C.c_void_p,C.c_uint64,C.POINTER(F)]
        cls.lib.resets.argtypes=[C.c_void_p];cls.lib.resets.restype=C.c_uint64
        cls.lib.segment.argtypes=[C.c_uint64,C.POINTER(F),C.POINTER(F),C.POINTER(F),C.POINTER(F)]

    def setUp(self):
        self.buffer=self.lib.new_buffer(1_000_000)

    def tearDown(self):
        self.lib.free_buffer(self.buffer)

    def push(self,t,p,rotation=IDENTITY):
        return self.lib.push(self.buffer,t,(F*3)(*p),(F*12)(*rotation))

    def read(self,t):
        result=(F*16)()
        return tuple(result) if self.lib.read_pose(self.buffer,t,result) else None

    def sample(self,t,yaw_a=0,yaw_b=0):
        result=(F*16)()
        self.assertTrue(self.lib.segment(t,(F*8)(0,0,0,0,10,0,0,0),(F*12)(*basis(yaw_a)),(F*12)(*basis(yaw_b)),result))
        return tuple(result)

    def test_midpoint_rotation_and_orthonormal_basis(self):
        p=self.sample(150,0,math.pi/2)
        self.assertAlmostEqual(p[0],5,places=5)
        self.assertAlmostEqual(math.atan2(p[12],p[14]),math.pi/4,places=5)
        r=p[4:]
        for i in (0,4,8):
            self.assertAlmostEqual(sum(x*x for x in r[i:i+3]),1,places=5)
        for i,j in ((0,4),(0,8),(4,8)):
            self.assertAlmostEqual(sum(r[i+k]*r[j+k] for k in range(3)),0,places=5)

    def test_heading_wrap_uses_short_path(self):
        p=self.sample(150,math.radians(179),math.radians(-179))
        self.assertAlmostEqual(abs(math.atan2(p[12],p[14])),math.pi,places=5)
        self.assertAlmostEqual(self.sample(50)[0],0)
        self.assertAlmostEqual(self.sample(250)[0],10)

    def test_buffer_delay_and_pause_holds_newest(self):
        self.push(1_000_000,(0,10,0));self.push(1_050_000,(5,10,0));self.push(1_100_000,(10,10,0))
        self.assertAlmostEqual(self.read(1_175_000)[0],7.5,places=4)
        self.assertAlmostEqual(self.read(2_000_000)[0],10,places=4)

    def test_duplicate_gap_teleport_and_ring_capacity(self):
        self.assertTrue(self.push(1_000_000,(0,0,0)))
        self.assertFalse(self.push(1_000_000,(5,0,0)))
        self.push(1_300_001,(10,0,0));self.assertEqual(self.lib.resets(self.buffer),1)
        self.push(1_350_001,(1000,0,0));self.assertEqual(self.lib.resets(self.buffer),2)
        self.assertAlmostEqual(self.read(1_350_002)[0],1000)
        for i in range(100):self.push(1_400_001+i*50_000,(1000+i*.1,0,0))
        self.assertTrue(math.isfinite(self.read(6_400_001)[0]))

    def test_packet_jitter_reduces_frame_step_variance(self):
        jitter=(-8000,7000,-4000,5000,0,-6000,8000)
        packets=[(1_000_000+i*50_000+jitter[i%len(jitter)],i*.5) for i in range(90)]
        cursor=0;raw=0;smooth_values=[];raw_values=[]
        for t in range(1_250_000,5_000_000,16000):
            while cursor<len(packets) and packets[cursor][0]<=t:
                timestamp,raw=packets[cursor];self.push(timestamp,(raw,0,0));cursor+=1
            sample=self.read(t)
            if sample:
                smooth_values.append(sample[0]);raw_values.append(raw)
                self.assertLess(abs(sample[0]-(t-1_100_000)/100_000),.11)
        smooth_steps=[b-a for a,b in zip(smooth_values,smooth_values[1:])]
        raw_steps=[b-a for a,b in zip(raw_values,raw_values[1:])]
        self.assertLess(statistics.pstdev(smooth_steps),statistics.pstdev(raw_steps)*.3)
        self.assertGreater(min(smooth_steps),0)

    def push_timed(self,arrival,source,p,rotation=IDENTITY):
        return self.lib.push_timed(self.buffer,arrival,source,(F*3)(*p),(F*12)(*rotation))

    def test_sender_timing_driving_speed_jitter_batches_and_missing_packets(self):
        from benchmark_pose_jitter import simulate
        for scenario in ('jitter','batch','loss','turning-batch','turning-loss'):
            with self.subTest(scenario=scenario):
                old,new=simulate(False,scenario,library=self.lib),simulate(True,scenario,library=self.lib)
                self.assertLess(new['speed_std_m_s'],old['speed_std_m_s']*.05)
                self.assertLess(new['position_error_std_m'],old['position_error_std_m']*.1)
                self.assertEqual(new['hold_frames'],0)

    def test_sender_clock_epochs_drift_and_real_tsc_frequency(self):
        for frequency,epoch,drift in ((1_000_000,9_000_000_000,.0002),(3_000_000_000,8_000_000_000_000,-.0002)):
            b=self.lib.new_buffer(frequency)
            values=[]
            try:
                for i in range(400):
                    arrival=frequency*10+i*frequency//20
                    source=epoch+round(i*50_000*(1+drift))
                    self.assertTrue(self.lib.push_timed(b,arrival,source,(F*3)(i*3,0,0),(F*12)(*IDENTITY)))
                    out=(F*16)()
                    self.assertTrue(self.lib.read_pose(b,arrival,out))
                    if i>50:values.append(out[0])
                speeds=[(y-x)*20 for x,y in zip(values,values[1:])]
                self.assertLess(max(abs(speed-60) for speed in speeds),.04)
            finally:self.lib.free_buffer(b)

    def test_clock_rate_error_cannot_accumulate_one_second_of_delay(self):
        # Receiver calibration / sender-clock rate error must not put samples in
        # the future: every received position was sampled before its arrival.
        worst_lag=0.
        for i in range(1800):
            arrival=10_000_000+i*50_000
            source=9_000_000_000+i*51_000
            self.assertTrue(self.push_timed(arrival,source,(i*3.,0,0)))
            if i>100:
                lag=(i*3.-self.read(arrival)[0])/60.
                worst_lag=max(worst_lag,lag)
        self.assertLess(worst_lag,.16)

    def test_prediction_stops_after_50ms_and_long_gap_reanchors(self):
        epoch=9_000_000_000
        self.assertTrue(self.push_timed(1_000_000,epoch,(0,0,0)))
        self.assertTrue(self.push_timed(1_050_000,epoch+50_000,(3,0,0)))
        self.assertAlmostEqual(self.read(1_175_000)[0],4.5,places=4)
        self.assertAlmostEqual(self.read(1_200_000)[0],6,places=4)
        self.assertAlmostEqual(self.read(9_000_000)[0],6,places=4)
        self.assertTrue(self.push_timed(10_000_000,epoch+9_000_000,(500,0,0)))
        self.assertAlmostEqual(self.read(10_000_001)[0],500)

    def test_bad_source_clock_rejected_and_fast_prediction_distance_bounded(self):
        epoch=9_000_000_000
        self.assertTrue(self.push_timed(1_000_000,epoch,(0,0,0)))
        self.assertFalse(self.push_timed(1_010_000,epoch,(1,0,0)))
        self.assertFalse(self.push_timed(1_020_000,epoch-1,(1,0,0)))
        self.assertFalse(self.push_timed(1_030_000,2**53+1,(1,0,0)))
        self.assertTrue(self.push_timed(1_050_000,epoch+50_000,(10,0,0)))
        self.assertAlmostEqual(self.read(2_000_000)[0],10) # >5m prediction refused.

    def test_on_time_stop_and_legacy_transition_do_not_overshoot(self):
        epoch=9_000_000_000
        for i,x in enumerate((0,3,3,3)):
            self.assertTrue(self.push_timed(1_000_000+i*50_000,epoch+i*50_000,(x,0,0)))
        self.assertAlmostEqual(self.read(2_000_000)[0],3)
        self.assertTrue(self.push_timed(2_100_000,0,(8,0,0)))
        self.assertAlmostEqual(self.read(3_000_000)[0],8)


if __name__=='__main__':unittest.main()
