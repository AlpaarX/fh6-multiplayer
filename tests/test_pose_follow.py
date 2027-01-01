import unittest
from dataclasses import replace
from pose_follow import FollowPlayer
from pose_protocol import Pose, IDENTITY, LEAVE


class FollowTests(unittest.TestCase):
    anchor={'car_id':4222,'position':[0,10,0],'basis':IDENTITY}
    source=Pose(1,100,1,3917,(10,20,30),IDENTITY,sampled_us=9_000_000_000)

    def setUp(self):self.follow=FollowPlayer(200,self.anchor)

    def test_bootstrap_then_exact_source_timestamp_and_relative_offset(self):
        first=self.follow.next_pose(1)
        self.assertEqual(first.sampled_us,1)
        self.assertEqual(first.position,(4,10,12))
        self.assertIsNone(self.follow.next_pose(2))
        self.assertTrue(self.follow.update(self.source,10))
        echo=self.follow.next_pose(2)
        self.assertEqual((echo.peer,echo.stream),(2,200))
        self.assertEqual(echo.sampled_us,self.source.sampled_us)
        self.assertEqual(echo.car_id,3917)
        self.assertEqual(echo.position,(14,20,42))
        self.assertEqual(echo.basis,self.source.basis)
        self.assertIsNone(self.follow.next_pose(3))

    def test_turning_rotates_offset_with_the_car(self):
        basis=(0,0,-1,0,0,1,0,0,1,0,0,0)
        self.follow.update(replace(self.source,basis=basis),10)
        self.assertEqual(self.follow.next_pose(1).position,(22,20,26))

    def test_replays_other_peers_backwards_clock_and_stale_source(self):
        self.assertFalse(self.follow.update(replace(self.source,peer=3),10))
        self.assertFalse(self.follow.update(replace(self.source,sampled_us=0),10))
        self.assertTrue(self.follow.update(self.source,10))
        self.assertFalse(self.follow.update(self.source,10.1))
        self.assertFalse(self.follow.update(replace(self.source,sequence=2,sampled_us=self.source.sampled_us-1),10.1))
        self.assertFalse(self.follow.expired(10.9,0))
        self.assertFalse(self.follow.expired(11.1,0))
        self.assertTrue(self.follow.expired(20.1,0))
        self.follow.update(replace(self.source,kind=LEAVE,sequence=2),10.2)
        self.assertTrue(self.follow.left)

    def test_preflight_gap_keeps_peer_alive_without_fabricating_motion_time(self):
        self.follow.update(self.source,10)
        first=self.follow.next_pose(1,10)
        self.assertIsNone(self.follow.next_pose(2,10.1))
        keepalive=self.follow.next_pose(2,10.3)
        self.assertEqual(keepalive.sampled_us,first.sampled_us)
        self.assertEqual(keepalive.position,first.position)
        self.assertFalse(self.follow.expired(12,0))
        self.assertEqual(self.follow.source_poses,1)

    def test_road_speed_qualification_requires_sustained_real_source_motion(self):
        for i in range(121):
            self.follow.update(replace(self.source,sequence=i+1,position=(i*3,20,30),sampled_us=self.source.sampled_us+i*50_000),i*.05)
        self.assertAlmostEqual(self.follow.max_speed_kmh,216)
        self.assertAlmostEqual(self.follow.max_fast_seconds,6)
        parked=FollowPlayer(200,self.anchor)
        for i in range(121):
            parked.update(replace(self.source,sequence=i+1,sampled_us=self.source.sampled_us+i*50_000),i*.05)
        self.assertEqual(parked.max_speed_kmh,0)
        self.assertEqual(parked.max_fast_seconds,0)
        # A teleport cannot qualify as real road-speed driving.
        parked.update(replace(self.source,sequence=122,position=(10000,20,30),sampled_us=self.source.sampled_us+121*50_000),6.05)
        self.assertEqual(parked.max_speed_kmh,0)

if __name__=='__main__':unittest.main()
