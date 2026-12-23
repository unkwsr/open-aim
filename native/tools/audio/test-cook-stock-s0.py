"""Focused cooker tests, no proprietary assets required."""
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
import wave

import numpy as np

spec = importlib.util.spec_from_file_location("cook_stock_s0", Path(__file__).with_name("cook-stock-s0.py"))
cook = importlib.util.module_from_spec(spec)
spec.loader.exec_module(cook)


def row(wem, perspective, layer, db=0):
    return {"wem_id":wem,"persp":perspective,"layer":layer,"vol_db":db}


class CookTests(unittest.TestCase):
    def test_share_variants_not_simultaneous_and_preserve_gain(self):
        rows=[row(i,"FP","0_2",-6) for i in [1,2,3]]
        rows += [row(i,"TP","1_6",-16) for i in [1,2,3]]
        rows += [row(4,"FP","0_0"),row(5,"FP","0_0"),row(6,"TP","1_0"),row(7,"TP","1_0"),
                 row(8,"TP","1_2"),row(9,"TP","1_2")]
        fp,_=cook.split_event(rows,"FP")
        self.assertEqual(sorted(len(v) for v in fp.values()),[2,3])
        self.assertEqual([x["vol_db"] for x in fp["common:0_2:-6"]],[-6]*3)
        tp,label=cook.split_event(rows,"TP","front")
        self.assertEqual(sorted(len(v) for v in tp.values()),[2,3])
        self.assertEqual(label,"unlabelled TP shared across aspects")
        tp2,_=cook.split_event(rows,"TP","back")
        self.assertEqual(tp,tp2)

    def test_named_direction_uses_only_close_layer_and_common(self):
        rows=[row(1,"TP","Wp_Fire_TP_CU_Front_1"),row(2,"TP","Wp_Fire_TP_CU_Back_1"),
              row(3,"TP","Wp_Fire_TP_Dist_Front_1"),row(4,"ANY","Wp_Fire_LFE_1"),
              row(5,"FP","Wp_Fire_FP_Tail_1"),row(6,"TP","Wp_Fire_TP_CU_Front_2")]
        tp,label=cook.split_event(rows,"TP","front")
        self.assertEqual(label,"named CU aspect")
        self.assertEqual({r["wem_id"] for v in tp.values() for r in v},{1,4,6})

    def test_pcm_headroom_and_relative_layer_gain(self):
        with tempfile.TemporaryDirectory() as temp:
            path=Path(temp)
            a,b=path/"a.wav",path/"b.wav"
            a.write_bytes(cook.wav_bytes(np.full((4800,1),2048,dtype="<i2")))
            b.write_bytes(cook.wav_bytes(np.full((4800,2),4096,dtype="<i2")))
            result=cook.mix_layers([(a,0),(b,-6.020599913279624)],2)
            self.assertTrue(np.allclose(result,4096,atol=1))
            self.assertEqual(result.shape,(4800,2))
            loud=cook.mix_layers([(a,24),(b,24)],2)
            self.assertLessEqual(np.abs(loud.astype(np.int32)).max(),round(cook.PEAK*32767))
            normalized=cook.mix_layers([(a,0)],2,-14.6)
            self.assertAlmostEqual(cook.loudest_rms(normalized.astype(float)/32767),10**(-14.6/20),places=4)
            self.assertEqual(cook.sample_shape(a),(4800,1))

    def test_notify_link_time_and_event_not_name_guess(self):
        event="Play_Wp_Some_Foley_FP"
        doc=[{"Type":"AnimMontage","Properties":{"SlotAnimTracks":[{"AnimTrack":{"AnimSegments":[{
             "StartPos":0,"AnimStartTime":0,"AnimEndTime":2,"AnimPlayRate":1}]}}],
             "Notifies":[{"NotifyName":"Aud","Notify":{"ObjectName":"Aud_AnimNotify_C'Clip:Aud_AnimNotify_C_2'"},
                          "LinkMethod":"EAnimLinkMethod::Absolute","LinkValue":.75}]}},
             {"Type":"Aud_AnimNotify_C","Name":"Aud_AnimNotify_C_2","Properties":{"Event":{"ObjectName":f"AkAudioEvent'{event}'"}}}]
        with tempfile.TemporaryDirectory() as temp:
            path=Path(temp)/"clip.json"
            path.write_text(json.dumps(doc))
            self.assertEqual(cook.montage(path),(2.,[(.75,event)]))
        self.assertEqual(cook.event_key("Play_Wp_TourDeForce_Equip_Grab_FP"),cook.event_key("Play_Wp_Ability_X_Equip_Grab_FP"))

    def test_shell_cycle_notifies_repeat_without_whole_reload_replay(self):
        e=[(.03,"intro"),(.36,"insert"),(.67,"click"),(.9,"exit")]
        result=cook.shell_hits("bucky",3,e,130/60,(14/60,42/60),(30,130))
        self.assertEqual(sum(name=="intro" for _,name in result),1)
        self.assertEqual(sum(name=="insert" for _,name in result),3)
        self.assertNotIn("exit",[name for _,name in result])
        self.assertTrue(all(0<=time<1.5 for time,_ in result))
        e=[(.04,"intro"),(.3923,"insert"),(1.7,"exit")]
        result=cook.shell_hits("marshal",5,e,140/60,(16/60,.8),(33,140))
        self.assertEqual(sum(name=="insert" for _,name in result),5)
        self.assertEqual(sum(name=="exit" for _,name in result),1)

    def test_marshal_last_seat_and_authored_outro_at_one_speed(self):
        duration=140/60
        marker=(33,140)
        seat=.55
        events=[(.04,"intro"),(.3923,"insert"),(seat,"seat"),(.6471243,"port"),
                (.9806763,"grab"),(1.1422372,"lever_out"),(1.3844459,"lever_in"),(1.7046201,"finish")]
        for n in range(1,6):
            with self.subTest(rounds=n):
                hits=cook.shell_hits("marshal",n,events,duration,(16/60,.8),marker)
                tail_names={"grab","lever_out","lever_in","finish"}
                actual={name:t for t,name in hits if name in tail_names}
                self.assertEqual(set(actual),tail_names)
                last_seat=(n-1)*.5+.3125
                self.assertAlmostEqual(n*.5-last_seat,.1875)
                for source,name in events:
                    if name in actual:
                        self.assertAlmostEqual(actual[name],last_seat+source-seat)
                        self.assertGreater(actual[name],n*.5)
                self.assertAlmostEqual(cook.shell_end_seconds("marshal",n,duration,marker),
                                       last_seat+duration-seat)
                self.assertTrue(all(0<=time<cook.shell_end_seconds("marshal",n,duration,marker)
                                    for time,_ in hits))
                self.assertEqual(sum(name=="insert" for _,name in hits),n)
                self.assertEqual(sum(name=="seat" for _,name in hits),n)

    def test_disk_headroom_scales_with_assets_and_optional_floor(self):
        self.assertEqual(cook.required_free_bytes(40*cook.MIB),256*cook.MIB)
        self.assertEqual(cook.required_free_bytes(130*cook.MIB),388*cook.MIB)
        self.assertEqual(cook.required_free_bytes(130*cook.MIB,40960),40960*cook.MIB)
        with self.assertRaises(ValueError):
            cook.required_free_bytes(0,-1)

    def test_bandit_visual_timing_inverse(self):
        hi=146/152
        for frac in np.linspace(0,hi,101):
            x=cook.invert_monotonic(cook.bandit_phase,float(frac),hi)
            self.assertAlmostEqual(cook.bandit_phase(x),frac,places=10)
        # Half of the game clock reaches half of the 106-frame visible hand span,
        # not half of the old 146-frame trimmed clip.
        self.assertAlmostEqual(cook.bandit_phase(73/152),53/152)
        self.assertAlmostEqual(cook.bandit_phase(0),0)
        self.assertAlmostEqual(cook.bandit_phase(146/152),146/152)
        # The source wrist crossing at f27..28 is locally slowed without
        # distorting either end of the f20..35 window (Mag_In at f35).
        def game_phase(hand): return hand*146/(106*152)
        for hand in (20.,27.5,35.):
            self.assertAlmostEqual(cook.bandit_phase(game_phase(hand)),hand/152)
        self.assertAlmostEqual(cook.bandit_phase(game_phase(27.5+.1))*152,
                               27.5+.1-.60*.1*(1-(.1/7.5)**2)**2)
        samples=[cook.bandit_phase(x) for x in np.linspace(0,hi,4097)]
        self.assertTrue(all(b>a for a,b in zip(samples,samples[1:])))
        # Exact cooked reference times from the 11 Compact FP reload notify rows.
        source_seconds=[0.,.016667,.083333,.166667,.521577,.583333,1.,1.10402,1.123676,1.305239,1.477594]
        delays=[round(cook.invert_monotonic(cook.bandit_phase,t/(152/60),hi)/hi*1500) for t in source_seconds]
        self.assertEqual(delays,[0,14,71,142,457,495,849,937,954,1108,1255])


if __name__=="__main__":
    unittest.main()
