// creator-boxyard-v1: the Boxyard arena (made as "v2") as a place in New drill. It is a training-range drill made of crates, so every
// crate can be moved or deleted. Layout: tools/aim-rush-boxyard/layout-v2.mjs.
// covers: [id, x, z, width, depth, height]; starts: [x, z], the first is the main one.
const ARENA = { x0: -18, x1: 18, z0: -20, z1: 20 };
export const BOXYARDS = [
  { id: "boxyard", label: "Boxyard", arena: ARENA, starts: [[0,17],[-3.5,17.5],[-11.5,16.5],[4,17],[10.5,17]], covers: [
    ["start-wall",0,14,4,2,2.7],
    ["left-1",-11.5,10,3.5,3.5,2.7],
    ["left-wing-1",-15.5,4,5,2,2.7],
    ["left-stack",-9.5,0,3.5,4.5,3.6],
    ["left-head",-14,-5,2.4,1.4,1.4],
    ["left-wing-2",-16.25,-11,3.5,2.5,2.7],
    ["mid-head",-3.75,7.5,2.4,1.4,1.4],
    ["mid-near-right",5,9,3.5,3,2.7],
    ["center-a",-2,1.5,4,3,2.7],
    ["center-b",1.75,-0.5,3.5,3,2.7],
    ["mid-far",-3,-5.25,3.5,2.5,2.7],
    ["far-left",-6.5,-11,4,3,2.7],
    ["far-right",5,-11.5,4.5,3,2.7],
    ["back-right",10,-17.5,2.5,5,2.7],
    ["back-head",-1,-17,2.4,1.4,1.4],
    ["right-1",11.5,11,3,3,2.7],
    ["right-2",10,2.5,3.5,4.5,3.6],
    ["right-3",10.25,-5,4.5,3.5,2.7],
    ["lane-head",15.25,-2,1.6,1.4,1.4],
  ] },
];
