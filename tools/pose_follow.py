"""Local simulated peer driven by real outgoing poses; never reads game memory."""
import math
from pose_protocol import Pose, POSE, LEAVE, validate


class FollowPlayer:
    def __init__(self, stream, anchor, car_id=None, ahead=12., right=4.):
        self.stream,self.anchor,self.car_id=stream,anchor,car_id
        self.ahead,self.right=ahead,right
        self.source=None;self.published=None;self.announced=False;self.seen=None;self.left=False
        self.last_heartbeat=None
        self.max_speed_kmh=0.;self.fast_seconds=0.;self.max_fast_seconds=0.;self.source_poses=0

    def update(self, source, now):
        validate(source)
        if source.peer!=1:return False
        if source.kind==LEAVE:
            if self.source and source.stream==self.source.stream and source.sequence>self.source.sequence:
                self.left=True
            return False
        if not source.sampled_us:return False
        previous=self.source
        if previous and source.stream==previous.stream and (source.sequence<=previous.sequence or source.sampled_us<=previous.sampled_us):return False
        if previous and source.stream==previous.stream:
            dt=(source.sampled_us-previous.sampled_us)/1_000_000
            distance=math.dist(source.position,previous.position)
            if .005<=dt<=.5 and distance<75:
                speed=distance/dt*3.6
                if speed<=540:
                    self.max_speed_kmh=max(self.max_speed_kmh,speed)
                    self.fast_seconds=self.fast_seconds+dt if speed>=100 else 0.
                    self.max_fast_seconds=max(self.max_fast_seconds,self.fast_seconds)
                else:self.fast_seconds=0.
            else:self.fast_seconds=0.
        else:self.fast_seconds=0.
        self.source=source;self.seen=now;self.source_poses+=1
        return True

    def expired(self,now,started):
        return now-(self.seen if self.seen is not None else started)>(10. if self.seen is not None else 10.)

    def next_pose(self,sequence,now=None):
        if self.source is None:
            if self.announced and (now is None or self.last_heartbeat is not None and now-self.last_heartbeat<.25):return None
            self.announced=True
            # Announce timed capability so the relay sends its cached timed pose.
            # The first real source sample reanchors the receiver before motion.
            source=Pose(1,1,1,self.anchor['car_id'],tuple(self.anchor['position']),tuple(self.anchor['basis']),sampled_us=1)
        else:
            source=self.source;identity=(source.stream,source.sequence)
            if identity==self.published and (now is None or self.last_heartbeat is not None and now-self.last_heartbeat<.25):return None
            self.published=identity
        self.last_heartbeat=now
        position=tuple(source.position[i]+source.basis[8+i]*self.ahead+source.basis[i]*self.right for i in range(3))
        return Pose(2,self.stream,sequence,self.car_id if self.car_id is not None else source.car_id,
                    position,source.basis,POSE,source.sampled_us)
