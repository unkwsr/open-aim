<?php

use App\Enums\EggFormat;
use App\Models\Allocation;
use App\Models\Server;
use App\Services\Eggs\Sharing\EggExporterService;

$aimval = Server::query()->where('name', 'AimVal')->with('allocation:id,port')
    ->get(['id', 'uuid', 'node_id', 'allocation_id', 'status']);
if (getenv('AIMVAL_DEPLOY_PREFLIGHT') === '1') {
    echo json_encode(['aimval' => $aimval], JSON_THROW_ON_ERROR), PHP_EOL;
    return;
}

$egg = json_decode(app(EggExporterService::class)->handle(29, EggFormat::JSON), true,
    512, JSON_THROW_ON_ERROR);

echo json_encode([
    'egg29' => [
        'keys' => array_keys($egg),
        'version' => $egg['meta']['version'],
        'startup' => $egg['startup_commands'],
        'config' => $egg['config'],
        'installContainer' => $egg['scripts']['installation']['container'],
        'variableKeys' => array_keys($egg['variables'][0] ?? []),
    ],
    'node5' => Allocation::query()->where('node_id', 5)->orderBy('port')
        ->get(['id', 'ip', 'port', 'server_id']),
    'aimval' => $aimval,
], JSON_PRETTY_PRINT | JSON_UNESCAPED_SLASHES | JSON_THROW_ON_ERROR), PHP_EOL;
