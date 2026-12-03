<?php

use App\Enums\EggFormat;
use App\Models\Allocation;
use App\Models\Node;
use App\Models\Server;
use App\Models\User;
use App\Services\Allocations\AssignmentService;
use App\Services\Eggs\Sharing\EggImporterService;
use App\Services\Servers\ServerCreationService;
use Illuminate\Support\Facades\Cache;

$result = Cache::lock('aimval-server-create', 120)->block(10, function (): Server {
    $existing = Server::query()->where('name', 'AimVal')->first();
    if ($existing) {
        return $existing;
    }

    $ownerName = getenv('AIMVAL_PANEL_USER');
    if (!$ownerName) {
        throw new RuntimeException('Set AIMVAL_PANEL_USER to the panel username.');
    }
    $owner = User::query()->where('username', $ownerName)->firstOrFail();
    $node = Node::query()->findOrFail(5);
    $firstPort = getenv('AIMVAL_ALLOC_PORT') ?: '7000';
    if (!preg_match('/^7[0-9]{3}$/D', $firstPort)) {
        throw new RuntimeException('AIMVAL_ALLOC_PORT must be in 7000 to 7999.');
    }
    $used = Allocation::query()->where('node_id', $node->id)
        ->whereBetween('port', [7000, 7999])->pluck('port')->flip();
    $port = (int) $firstPort;
    while ($port < 8000 && $used->has($port)) {
        ++$port;
    }
    if ($port >= 8000) {
        throw new RuntimeException('No free AimVal port at or above AIMVAL_ALLOC_PORT.');
    }

    $eggJson = file_get_contents(__DIR__ . '/egg-aimval-server.json');
    if ($eggJson === false) {
        throw new RuntimeException('Could not read the AimVal egg.');
    }
    $egg = app(EggImporterService::class)->fromContent($eggJson, EggFormat::JSON);

    [$allocation] = app(AssignmentService::class)->handle($node, [
        'allocation_ip' => '0.0.0.0',
        'allocation_ports' => [(string) $port],
    ]);

    try {
        return app(ServerCreationService::class)->handle([
            'name' => 'AimVal',
            'node_id' => $node->id,
            'owner_id' => $owner->id,
            'egg_id' => $egg->id,
            'allocation_id' => $allocation,
            'memory' => 512,
            'swap' => 0,
            'disk' => 2048,
            'io' => 500,
            'cpu' => 100,
            'environment' => [
                'SERVER_NAME' => 'AimVal',
                'MAX_ROOMS' => '16',
                'AIMVAL_BINARY_URL' => '',
                'AIMVAL_BINARY_SHA256' => '',
            ],
            'start_on_completion' => false,
        ]);
    } catch (Throwable $error) {
        Allocation::query()->whereKey($allocation)->whereNull('server_id')->delete();
        throw $error;
    }
});

echo json_encode([
    'id' => $result->id,
    'uuid' => $result->uuid,
    'port' => $result->allocation?->port,
], JSON_THROW_ON_ERROR), PHP_EOL;
