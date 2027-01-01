import ctypes,json,math,subprocess,tempfile,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
class PlayerProjectionTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp=tempfile.TemporaryDirectory();src=Path(cls.tmp.name)/'projection.c';lib=src.with_suffix('.so')
        src.write_text('#include "ui/player_projection.h"\nint project(const float *v,const float *f,const float *p,float *o){return player_project(v,f,p,o);}\n')
        subprocess.run(['cc','-shared','-fPIC','-O2','-I',str(ROOT/'src'),str(src),'-o',str(lib)],check=True,capture_output=True)
        cls.fn=ctypes.CDLL(str(lib)).project;cls.fn.argtypes=[ctypes.POINTER(ctypes.c_float)]*4;cls.fn.restype=ctypes.c_int
    @classmethod
    def tearDownClass(cls):cls.tmp.cleanup()
    def project(self,p,view=None,far=None):
        view=view or [1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1]
        far=far or [-500,250,1000,1,500,250,1000,1,-500,-250,1000,1,500,-250,1000,1]
        output=(ctypes.c_float*2)();ok=self.fn((ctypes.c_float*16)(*view),(ctypes.c_float*16)(*far),(ctypes.c_float*3)(*p),output)
        return bool(ok),list(output)
    def test_center_right_and_above_from_frustum(self):
        for point,expected in [((0,0,10),(.5,.5)),((2.5,0,10),(.75,.5)),((0,1.25,10),(.5,.25))]:
            ok,value=self.project(point);self.assertTrue(ok)
            for x,y in zip(value,expected):self.assertAlmostEqual(x,y,places=5)
    def test_behind_offscreen_distant_nan_and_broken_layout(self):
        for point in ((0,0,-10),(10,0,10),(0,0,251),(float('nan'),0,10)):
            self.assertFalse(self.project(point)[0])
        bad=[2,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1]
        self.assertFalse(self.project((0,0,10),view=bad)[0])
        self.assertFalse(self.project((0,0,10),far=[0]*16)[0])
    def test_asymmetric_frustum_has_its_own_center(self):
        far=[-400,300,1000,1,600,300,1000,1,-400,-200,1000,1,600,-200,1000,1]
        ok,p=self.project((1,.5,10),far=far);self.assertTrue(ok)
        for x in p:self.assertAlmostEqual(x,.5,places=5)
    def test_captured_native_view_and_far_corners(self):
        saved=json.loads((ROOT/'tests/fixtures/camera-projection.json').read_text());v=saved['view']
        far=saved['far']
        # Invert the rigid native view to choose a point 20m along its actual forward axis.
        camera=[-sum(v[12+j]*v[i*4+j] for j in range(3)) for i in range(3)]
        world=[camera[i]+v[i*4+2]*20 for i in range(3)]
        ok,p=self.project(world,view=v,far=far);self.assertTrue(ok)
        for x in p:self.assertAlmostEqual(x,.5,places=3)
if __name__=='__main__':unittest.main()
