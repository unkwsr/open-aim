#include "av/core/json.hpp"
#include "av/sim/drill_history.hpp"
#include "sim_drill_fixture.hpp"

#include <doctest/doctest.h>

using namespace av::sim;

namespace {

DrillFile base_drill_with_shooter(double duration)
{
    DrillFile file;
    file.doc.rules.duration = duration;
    file.doc.rules.weapon = "vandal";
    file.doc.rules.fireMode = "single";
    file.doc.rules.scoring = "clicking";
    file.doc.rules.playerMovable = true; // Enable player movement
    
    // Set player spawn position
    file.doc.playerSpawn.position = {0, 0, 0};
    
    SceneBlock floor;
    floor.id = "floor";
    floor.position = {0, -0.5, 0};
    floor.size = {80, 1, 80};
    floor.color = "#888888";
    floor.collidable = true;
    file.doc.blocks.push_back(floor);
    
    SceneActor actor;
    actor.id = "shooter";
    actor.body.shape = BodyShape::humanoid;
    actor.body.headSize = 1;
    
    ShooterBehavior shooter;
    shooter.difficulty = "hard";
    shooter.reaction = {0.1, 0.1};
    shooter.aimErrorDeg = 0.0; // Perfect aim for testing
    shooter.maxRangeM = 60;
    actor.behaviors.push_back({BehaviorKind::shooter, shooter});
    
    file.doc.actors.push_back(actor);
    return file;
}

SceneSpawner fixed_spawner(std::string id, const SceneActor& actor, ScenePoint position)
{
    SceneSpawner node;
    node.id = std::move(id);
    node.actorTemplateId = actor.id;
    node.kind = SpawnerKind::fixed;
    node.maxAlive = 1;
    node.position = position;
    node.spawnDelay = {0, 0};
    return node;
}

}

TEST_CASE("Move-dodge reduces hits when strafing vs standing still")
{
    const test::DrillResources resources;
    int hitsStanding = 0;
    int hitsStrafing = 0;
    
    // Test 1: Player standing still (no strafe) for 2 seconds
    {
        auto file = base_drill_with_shooter(2.0); // 256 ticks at 128 Hz
        file.doc.spawners.push_back(fixed_spawner("bot", file.doc.actors[0], {0, 0, -10}));
        
        const auto world = test::drill_world(file.doc, resources.movement.capsule().walkableNormal);
        DrillRound round(file, test::rules, resources.bodies, resources.movement, 
                        resources.weapons, world.collision, world.projectiles, {.seed = 42});
        
        DrillInput input;
        int ticks = 0;
        while (!round.result().complete && ticks < 256) {
            round.step(input); // No movement input
            ++ticks;
        }
        
        hitsStanding = round.result().enemyShotsHit;
        std::cout << "Standing still: " << hitsStanding << " hits out of " 
                  << round.result().enemyShotsFaced << " shots\n";
        
        CHECK(hitsStanding > 0); // Should take some damage
    }
    
    // Test 2: Player strafing every 0.3s (38 ticks at 128 Hz) for 2 seconds
    {
        auto file = base_drill_with_shooter(2.0);
        file.doc.spawners.push_back(fixed_spawner("bot", file.doc.actors[0], {0, 0, -10}));
        
        const auto world = test::drill_world(file.doc, resources.movement.capsule().walkableNormal);
        DrillRound round(file, test::rules, resources.bodies, resources.movement, 
                        resources.weapons, world.collision, world.projectiles, {.seed = 42});
        
        DrillInput input;
        // Set initial view direction (facing forward, +Z)
        input.movement.view.yaw = 0;
        input.movement.view.pitch = 0;
        
        int ticks = 0;
        while (!round.result().complete && ticks < 256) {
            // Strafe left for ~0.3s, then right for ~0.3s
            const double phase = (ticks % 38) / 38.0;
            input.movement.strafe = phase < 0.5 ? -1.0 : 1.0;
            // Also set forward movement to ensure player actually moves
            input.movement.forward = 1.0;
            
            round.step(input);
            ++ticks;
        }
        
        hitsStrafing = round.result().enemyShotsHit;
        std::cout << "Strafing: " << hitsStrafing << " hits out of " 
                  << round.result().enemyShotsFaced << " shots\n";
        
        // Strafing should take fewer or equal hits due to move-dodge
        CHECK(hitsStrafing <= hitsStanding); // Expect reduction with move-dodge enabled
    }
    
    // Test 3: Move-dodge disabled, strafing should not help
    {
        auto file = base_drill_with_shooter(2.0);
        file.doc.rules.extras["moveDodge"] = false;
        file.doc.spawners.push_back(fixed_spawner("bot", file.doc.actors[0], {0, 0, -10}));
        
        const auto world = test::drill_world(file.doc, resources.movement.capsule().walkableNormal);
        DrillRound round(file, test::rules, resources.bodies, resources.movement, 
                        resources.weapons, world.collision, world.projectiles, {.seed = 42});
        
        DrillInput input;
        // Set initial view direction (facing forward, +Z)
        input.movement.view.yaw = 0;
        input.movement.view.pitch = 0;
        
        int ticks = 0;
        while (!round.result().complete && ticks < 256) {
            const double phase = (ticks % 38) / 38.0;
            input.movement.strafe = phase < 0.5 ? -1.0 : 1.0;
            // Also set forward movement to ensure player actually moves
            input.movement.forward = 1.0;
            round.step(input);
            ++ticks;
        }
        
        const int hitsStrafingDisabled = round.result().enemyShotsHit;
        std::cout << "Strafing (move-dodge disabled): " << hitsStrafingDisabled 
                  << " hits out of " << round.result().enemyShotsFaced << " shots\n";
        
        // With move-dodge disabled, strafing should take same or more hits than enabled
        CHECK(hitsStrafingDisabled >= hitsStrafing);
    }
}