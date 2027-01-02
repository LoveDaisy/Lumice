window.BENCHMARK_DATA = {
  "lastUpdate": 1798886230319,
  "repoUrl": "https://github.com/LoveDaisy/Lumice",
  "entries": {
    "Single-worker Throughput": [
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "c783632e3c417579e93967446f9dfa988f7ff0ed",
          "message": "Merge pull request #873 from LoveDaisy/goal/use-discrete-gpu-and-rgba16f-for-high-res-previe\n\nUse discrete GPU and RGBA16F for high-res preview",
          "timestamp": "2026-12-24T11:34:33+08:00",
          "tree_id": "4fbd250a12c499635fdfbbd2a5d06cd6eb349344",
          "url": "https://github.com/LoveDaisy/Lumice/commit/c783632e3c417579e93967446f9dfa988f7ff0ed"
        },
        "date": 1798083447773,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 311464.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 563390,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 378056,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 341053.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "35475ecc74400a6251c1c80d9417880277723676",
          "message": "Merge pull request #874 from LoveDaisy/goal/share-gpu-orientation-and-root-parameter-packing\n\nShare GPU orientation and root parameter packing across CUDA and Metal",
          "timestamp": "2026-12-24T12:34:44+08:00",
          "tree_id": "72c68f18905b5d4de044b630e68b684c0d9d00f8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/35475ecc74400a6251c1c80d9417880277723676"
        },
        "date": 1798087053507,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 330947.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 534914.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 409128.7,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 316031.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "bb85a8d8d50ccbeb660a3a5161f5ca5a72a2ca16",
          "message": "Merge pull request #875 from LoveDaisy/goal/unify-projected-triangle-entry-for-generated-and\n\nUnify projected triangle entry for generated and continued GPU rays",
          "timestamp": "2026-12-24T14:17:44+08:00",
          "tree_id": "60742324698721a0e2428026aa8d41e8eb6cce1c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/bb85a8d8d50ccbeb660a3a5161f5ca5a72a2ca16"
        },
        "date": 1798093256545,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 401100.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 534867.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 439022.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 341119.9,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "b5031e07779fdf0d4c9eb337743a0d75fcf96050",
          "message": "Merge pull request #876 from LoveDaisy/goal/separate-finite-distance-sampling-eligibility-fr\n\nSeparate finite-distance sampling eligibility from GPU parameter packing",
          "timestamp": "2026-12-24T17:35:52+08:00",
          "tree_id": "b6680cbd0327eb2a64e9e8dcc2ae8d09803d03b0",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b5031e07779fdf0d4c9eb337743a0d75fcf96050"
        },
        "date": 1798105126213,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 335695.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 531658.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 438123.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 346531.3,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "08d9d7d27dd8ff41093ed41611ef1b20befb0792",
          "message": "Merge pull request #877 from LoveDaisy/goal/share-gpu-renderer-plane-layout-across-session-s\n\nShare GPU renderer plane layout across session setup and readback",
          "timestamp": "2026-12-24T18:46:47+08:00",
          "tree_id": "72fd78ef891a6ec5058a5b49a0db7aaf14720e2c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/08d9d7d27dd8ff41093ed41611ef1b20befb0792"
        },
        "date": 1798109439643,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 390026.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 532042.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 439838.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 318658,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "3d3e19c1ae09d26917b68ffea276e0a8b89309ec",
          "message": "Merge pull request #878 from LoveDaisy/goal/isolate-metal-session-preparation-from-retained\n\nIsolate Metal session preparation from retained accumulation and resource lifetime",
          "timestamp": "2026-12-24T20:27:53+08:00",
          "tree_id": "e09dff72931a145c1585621ab45d6295c276a09c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3d3e19c1ae09d26917b68ffea276e0a8b89309ec"
        },
        "date": 1798115461407,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 366767.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 534216.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 439386.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 360796.5,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "880fee53c8393639ff2f0f8165ab730bd293dbc8",
          "message": "Merge pull request #879 from LoveDaisy/goal/separate-cuda-session-setup-retained-buffers-and\n\nSeparate CUDA session setup, retained buffers and teardown responsibilities",
          "timestamp": "2026-12-24T22:12:23+08:00",
          "tree_id": "2390f6ac2ffd685859cbb3ad863433794c13512f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/880fee53c8393639ff2f0f8165ab730bd293dbc8"
        },
        "date": 1798121741821,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 347101.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 565006.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 429342.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 480980.4,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6973P-C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "e3357b5717c087cb8ecb528d71640a47ab03aa11",
          "message": "Merge pull request #880 from LoveDaisy/goal/unify-metal-crystal-dispatch-completion-across-g\n\nUnify Metal crystal dispatch completion across generated and continuation roots",
          "timestamp": "2026-12-24T23:34:18+08:00",
          "tree_id": "6a0d780105bdfaafa5fc5a901c80af09df36c4d5",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e3357b5717c087cb8ecb528d71640a47ab03aa11"
        },
        "date": 1798126636057,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 332806.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 534158.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 378369.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 315728.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "759cfb21642f202fdef7016230a22a4d65b92226",
          "message": "Merge pull request #881 from LoveDaisy/goal/separate-cuda-layer-execution-from-root-preparat\n\nSeparate CUDA layer execution from root preparation and completion accounting",
          "timestamp": "2026-12-25T00:49:36+08:00",
          "tree_id": "de35fd8f426ffd486191a7d08d4f66e6ab0d310e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/759cfb21642f202fdef7016230a22a4d65b92226"
        },
        "date": 1798131211686,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 354971.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 564188.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 405956.2,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 363542.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "c82830cf0ef0f3c364c1ca4073278d6132521c3d",
          "message": "Merge pull request #883 from LoveDaisy/goal/promote-mc-verification-primitives-and-numerical\n\nPromote MC verification primitives and numerical boundary docs",
          "timestamp": "2026-12-25T11:44:07+08:00",
          "tree_id": "4dde8216eba0686e9ebe0ba96273cb98537b0e9e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/c82830cf0ef0f3c364c1ca4073278d6132521c3d"
        },
        "date": 1798170535385,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 329952.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 534824.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 587759.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 377511.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "9dd41871743158297f811d53e04612a7c1323ded",
          "message": "Merge pull request #884 from LoveDaisy/goal/smooth-nthelementp99-quantile-to-eliminate-spars\n\nSmooth NthElementP99 quantile to eliminate sparse-scene rank jump",
          "timestamp": "2026-12-25T12:08:08+08:00",
          "tree_id": "7d6bc9968af6d2376bfb4bb70adaec08a1c06bfe",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9dd41871743158297f811d53e04612a7c1323ded"
        },
        "date": 1798171859977,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 319765,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 532706.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 442552.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 315280.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "bc3efd0958f0d9e0e6b3cc8bfc9c164683e6f0e3",
          "message": "Merge pull request #882 from LoveDaisy/goal/randomize-default-gpu-seed-across-fresh-processe\n\nRandomize default GPU seed across fresh processes",
          "timestamp": "2026-12-25T13:03:24+08:00",
          "tree_id": "dd0a456b1bd7d7c31fb589bb3714d4adb29157fb",
          "url": "https://github.com/LoveDaisy/Lumice/commit/bc3efd0958f0d9e0e6b3cc8bfc9c164683e6f0e3"
        },
        "date": 1798175173630,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 319868.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 534865,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 380930.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 316787.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "108b98b8aafdc18327b91027f3b3bb1748ff537f",
          "message": "Merge pull request #885 from LoveDaisy/goal/generalize-and-ship-full-face-sun-entry-across-c\n\nGeneralize and ship Full-Face Sun Entry across CPU, Metal, and CUDA",
          "timestamp": "2026-12-25T23:04:22+08:00",
          "tree_id": "271a8020b0778202156ca34b155d9ce4a70258ac",
          "url": "https://github.com/LoveDaisy/Lumice/commit/108b98b8aafdc18327b91027f3b3bb1748ff537f"
        },
        "date": 1798211231513,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 376864.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 529519.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 544510.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 479735.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "a8ff6be4db3e602bd19a808d951ad020d82d5e7f",
          "message": "Merge pull request #886 from LoveDaisy/goal/cut-release-5-2-2\n\nCut release 5.2.2",
          "timestamp": "2026-12-25T23:48:15+08:00",
          "tree_id": "016171332c3c8909c710dd5730c3ec558dafbe6d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a8ff6be4db3e602bd19a808d951ad020d82d5e7f"
        },
        "date": 1798214000239,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 354695.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 530899.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 380403.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 316363.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "abc7c910e604a76cbe937fd9839c30b9af48f010",
          "message": "Merge pull request #887 from LoveDaisy/goal/unify-literal-raypath-capacity-to-64-hits\n\nUnify literal raypath capacity to 64 hits",
          "timestamp": "2026-12-26T03:39:54+08:00",
          "tree_id": "bbf7d80bf575138ee63866ae29db42dbd3049743",
          "url": "https://github.com/LoveDaisy/Lumice/commit/abc7c910e604a76cbe937fd9839c30b9af48f010"
        },
        "date": 1798227826185,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 411702.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 530605.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 463270.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 348819.2,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "d7d1ff27cecf519a61f60b1605b894a3c084a7c7",
          "message": "Merge pull request #888 from LoveDaisy/goal/eliminate-cpu-long-path-storage-overflow\n\nEliminate CPU long-path storage overflow",
          "timestamp": "2026-12-26T12:13:02+08:00",
          "tree_id": "2e46ccfc69037c89ce73417cf649d1f834e80f43",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d7d1ff27cecf519a61f60b1605b894a3c084a7c7"
        },
        "date": 1798258646637,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 318427.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 534819,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 376550.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 413658.5,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "316d88ecdb440ca4137b456047d1d5fd4ff4afe8",
          "message": "Merge pull request #889 from LoveDaisy/goal/accelerate-apple-silicon-sun-tracing-while-prese\n\nAccelerate Apple Silicon Sun tracing while preserving event order",
          "timestamp": "2026-12-26T15:04:38+08:00",
          "tree_id": "f40fb6cec9c566d5689403d5c757446ee45d9fd9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/316d88ecdb440ca4137b456047d1d5fd4ff4afe8"
        },
        "date": 1798268844231,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 653392.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 539950.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 427098.4,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 459350.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "a9df25d9e0a0c49a0a17975fd17d07186db7a6fe",
          "message": "Merge pull request #890 from LoveDaisy/goal/validate-adaptive-sun-replay-and-recover-batch-t\n\nValidate adaptive Sun replay and recover batch throughput",
          "timestamp": "2026-12-26T17:01:26+08:00",
          "tree_id": "adcc7b96880c7c03941e209088d489c635e9632d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a9df25d9e0a0c49a0a17975fd17d07186db7a6fe"
        },
        "date": 1798275854600,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 695765.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 737906.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 568081.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 391415.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "ca9c818c7d5889a39363ec9e0a58f9e14ca3c001",
          "message": "Merge pull request #891 from LoveDaisy/goal/dbfea9adf3853ad2\n\nAudit current ImGui usage and deliver the first improvement in Analyze overlay commands. Trace recurring friction across",
          "timestamp": "2026-12-27T03:00:35+08:00",
          "tree_id": "9539517b27dcac86c8bf7f0579ebf18d7bbac19a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/ca9c818c7d5889a39363ec9e0a58f9e14ca3c001"
        },
        "date": 1798311999551,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 525208.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 734226.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 474411.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 459659.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "ed31aeee5135504585ee654874d3f972245f73c2",
          "message": "Merge pull request #893 from LoveDaisy/goal/fix-cuda-lamp-placement-addressing\n\nFix CUDA Lamp placement addressing",
          "timestamp": "2026-12-27T04:29:15+08:00",
          "tree_id": "5b2591a4425a682caecf17efa8a65ac51c990898",
          "url": "https://github.com/LoveDaisy/Lumice/commit/ed31aeee5135504585ee654874d3f972245f73c2"
        },
        "date": 1798317261596,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 815745.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 680439,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 677774.3,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 415547.8,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "c892dca25dad6d8cb2704478b5f1574951bbd211",
          "message": "Merge pull request #894 from LoveDaisy/goal/keep-snapshot-pixels-valid-only-for-their-epoch\n\nfix(server): bind snapshot validity to its frozen epoch",
          "timestamp": "2026-12-27T05:42:46+08:00",
          "tree_id": "91e170546181708978801a7d05af138b781fb154",
          "url": "https://github.com/LoveDaisy/Lumice/commit/c892dca25dad6d8cb2704478b5f1574951bbd211"
        },
        "date": 1798321556806,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 807993.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 736555.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 664084,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6973P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 417760.8,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "3bbb4b6a56168cde3b644e2844cf1a1435fdeb67",
          "message": "Merge pull request #895 from LoveDaisy/goal/preserve-digits-in-lamp-coordinate-edits\n\nfix(gui): preserve digits in Lamp coordinate edits",
          "timestamp": "2026-12-27T07:10:25+08:00",
          "tree_id": "af7c839a2661e3f1f8cccfe4677ab22d2a8b122d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3bbb4b6a56168cde3b644e2844cf1a1435fdeb67"
        },
        "date": 1798326816528,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 623996,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 674316.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 563139.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 469188.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "4490c562b369e9479120e144fca3c3ce52e95975",
          "message": "Merge pull request #897 from LoveDaisy/goal/restore-filtered-lamp-energy-across-hit-limits\n\nRestore filtered Lamp energy across hit limits",
          "timestamp": "2026-12-27T08:46:09+08:00",
          "tree_id": "28a0c559dac1f08c258edf84acebe12a7a78ead8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/4490c562b369e9479120e144fca3c3ce52e95975"
        },
        "date": 1798332603124,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 688141.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 680475.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 516602.7,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 394404.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0efe0e491db9d95c719c359242093f3752fcd89b",
          "message": "Merge pull request #896 from LoveDaisy/goal/unify-registered-view-scalar-editing\n\nUnify registered View scalar editing",
          "timestamp": "2026-12-27T09:05:33+08:00",
          "tree_id": "139950491e434c1fbc04cf249282727291481a00",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0efe0e491db9d95c719c359242093f3752fcd89b"
        },
        "date": 1798333689756,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 682140.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 679078.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 634530.5,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6973P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 439430,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "7b20251f2676e87c5e3ab79a717a4c8b924a52a9",
          "message": "Merge pull request #899 from LoveDaisy/goal/make-metal-throughput-checks-robust-to-cpu-gains\n\nMake Metal throughput checks robust to CPU gains",
          "timestamp": "2026-12-27T10:49:05+08:00",
          "tree_id": "09373f1e03346d1045cd875efdafca56454d482e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/7b20251f2676e87c5e3ab79a717a4c8b924a52a9"
        },
        "date": 1798340082958,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 892802.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 681502.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 700488.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 395459.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "f860e5ec18588385f211a288a25ee51c79ce9a64",
          "message": "Merge pull request #898 from LoveDaisy/goal/enable-frozen-lamp-path-discovery\n\nEnable frozen Lamp path discovery",
          "timestamp": "2026-12-27T11:18:16+08:00",
          "tree_id": "9cc06585511370c1444eb0abed19b362745c67a5",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f860e5ec18588385f211a288a25ee51c79ce9a64"
        },
        "date": 1798341925818,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 687721.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 676624.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 564178.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 475908.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "2e57c780d6aa9228947ae2f6d316363305120a68",
          "message": "Merge pull request #900 from LoveDaisy/goal/explain-unlimited-lamp-reach-in-both-editors\n\nExplain unlimited Lamp reach in both editors",
          "timestamp": "2026-12-27T11:36:26+08:00",
          "tree_id": "a708e1b0ef95b1a2df59ade465c4b06de1c1d8ef",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2e57c780d6aa9228947ae2f6d316363305120a68"
        },
        "date": 1798342749676,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 850413.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 678000.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 473669.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 625214.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "7c2c99c39f9255d2abb8e9f805ef61322e528eaf",
          "message": "Merge pull request #901 from LoveDaisy/goal/isolate-concurrent-lamp-roundtrip-fixtures\n\nIsolate concurrent Lamp roundtrip fixtures",
          "timestamp": "2026-12-27T12:23:41+08:00",
          "tree_id": "d807f93d936fc5a4c841b0b76093fe5eebc1de49",
          "url": "https://github.com/LoveDaisy/Lumice/commit/7c2c99c39f9255d2abb8e9f805ef61322e528eaf"
        },
        "date": 1798345589091,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 589230.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 736438,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 606346,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 438439.9,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "6d505a6bf93c0c113dadd6c374b2673f692fa761",
          "message": "Merge pull request #902 from LoveDaisy/goal/keep-analyze-busy-until-final-results-settle\n\nKeep Analyze busy until final results settle",
          "timestamp": "2026-12-27T13:24:17+08:00",
          "tree_id": "9005145ea812d7ee02c0e0c2bc8e054bf30f46b6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6d505a6bf93c0c113dadd6c374b2673f692fa761"
        },
        "date": 1798349209658,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 917204.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 679087.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 680993.2,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 477866.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "7d20620f8782a03579714afe6a343e2b4b0f6b70",
          "message": "Merge pull request #903 from LoveDaisy/goal/verify-selected-lamp-contributions-and-distance\n\nVerify selected Lamp contributions and distance conservation",
          "timestamp": "2026-12-27T13:59:28+08:00",
          "tree_id": "24fb98d34b6ae9504ba8c9ba50f4aa25d096c523",
          "url": "https://github.com/LoveDaisy/Lumice/commit/7d20620f8782a03579714afe6a343e2b4b0f6b70"
        },
        "date": 1798351355528,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 722894.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 680174.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 522853.2,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 397551.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "c9c18d3cb786db4a6c5e7ce4220e13a522367ab1",
          "message": "Merge pull request #904 from LoveDaisy/goal/measure-presented-preview-frames-and-accelerate\n\nMeasure presented preview frames and accelerate XYZ uploads",
          "timestamp": "2026-12-27T15:48:57+08:00",
          "tree_id": "5bcb9eec0ccb3dd6cc9a95b9f6466d8c831d6bac",
          "url": "https://github.com/LoveDaisy/Lumice/commit/c9c18d3cb786db4a6c5e7ce4220e13a522367ab1"
        },
        "date": 1798357904965,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 824324.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 679237.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 561437.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 394432.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "00086e017706d3ee75d47bfaebdc822d18b07d0c",
          "message": "Merge pull request #905 from LoveDaisy/goal/trace-sun-entry-and-exit-grazing-limits\n\nTrace Sun entry and exit grazing limits",
          "timestamp": "2026-12-27T16:41:38+08:00",
          "tree_id": "096ac0d5b730e5b2209884bab39825480aa88267",
          "url": "https://github.com/LoveDaisy/Lumice/commit/00086e017706d3ee75d47bfaebdc822d18b07d0c"
        },
        "date": 1798361279800,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 739177.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 679098.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 736918.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 397385.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "2188006602aef7ab30802b50050c01eef7a9bcb9",
          "message": "Merge pull request #906 from LoveDaisy/goal/exclude-previously-displayed-sources-from-steady\n\nExclude previously displayed sources from steady preview throughput",
          "timestamp": "2026-12-27T17:02:18+08:00",
          "tree_id": "7449458fceb71cda758cc5994f6b9e1cd382175f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2188006602aef7ab30802b50050c01eef7a9bcb9"
        },
        "date": 1798362318595,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 615605.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 737912.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 558164.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 424724.3,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "61d6f2faf71d6e63a0e7bc530f2a88f0c0d8f5a2",
          "message": "Merge pull request #907 from LoveDaisy/goal/prevent-repeated-sun-grazing-probes-and-inflated\n\nPrevent repeated Sun grazing probes and inflated coverage counts",
          "timestamp": "2026-12-27T18:08:19+08:00",
          "tree_id": "c9c85bc3b450ae4c42b4828143848d34bd64a0d3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/61d6f2faf71d6e63a0e7bc530f2a88f0c0d8f5a2"
        },
        "date": 1798366297086,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 742894.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 679201.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 683725.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 434764.7,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "3401efb69932a0e08e0ad26e5136b04d0d1dcf0c",
          "message": "Merge pull request #908 from LoveDaisy/goal/capture-selected-lamp-contributions-from-real-cp\n\nCapture selected Lamp contributions from real CPU tracing",
          "timestamp": "2026-12-27T18:51:12+08:00",
          "tree_id": "a59d5a63272425401add1d24ed633631dc4925b8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3401efb69932a0e08e0ad26e5136b04d0d1dcf0c"
        },
        "date": 1798368850360,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 718731.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 738520.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 624980.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6973P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 469891.6,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "833c17bdf455aef6e618a3304719098d7253bec2",
          "message": "Merge pull request #909 from LoveDaisy/goal/improve-first-picture-and-live-drag-presentation\n\nImprove first picture and live drag presentation",
          "timestamp": "2026-12-27T19:06:33+08:00",
          "tree_id": "6ac118c5aeb1b283001e5d1393e7f25084653c24",
          "url": "https://github.com/LoveDaisy/Lumice/commit/833c17bdf455aef6e618a3304719098d7253bec2"
        },
        "date": 1798370039852,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 791169.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 679699.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 689263.1,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 473738.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "bbefd7f0c5ab6f83f96e01c45a769c97b8fb1457",
          "message": "Merge pull request #910 from LoveDaisy/goal/recover-actual-selected-lamp-ray-geometry-for-in\n\nRecover actual selected Lamp ray geometry for inspection",
          "timestamp": "2026-12-27T20:12:51+08:00",
          "tree_id": "e24aab0a51773acf15c6961f6df1fc71ec7e79e1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/bbefd7f0c5ab6f83f96e01c45a769c97b8fb1457"
        },
        "date": 1798373795837,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 802268.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 737105.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 685200.5,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 389408,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "dc18dc1e8176d0ffbc59d1d5102beb88d08fb23d",
          "message": "Merge pull request #911 from LoveDaisy/goal/reject-mismatched-selected-lamp-batches-before-t\n\nReject mismatched selected Lamp batches before tracing",
          "timestamp": "2026-12-27T20:29:13+08:00",
          "tree_id": "60a95ebe9413e61b1719653ba969d1a2fdf337f6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/dc18dc1e8176d0ffbc59d1d5102beb88d08fb23d"
        },
        "date": 1798375013461,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 802790.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 677275.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 485404.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 419234.1,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "d0c1168801db64ad3cbf7836751fac98be60ae23",
          "message": "Merge pull request #916 from LoveDaisy/goal/show-read-only-sun-grazing-overlays\n\nShow read-only Sun grazing overlays",
          "timestamp": "2026-12-27T21:03:04+08:00",
          "tree_id": "9a03fadac9f031846dffc3f09f0e802b20ccf56e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d0c1168801db64ad3cbf7836751fac98be60ae23"
        },
        "date": 1798377121375,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 911062.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 680902.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 571484.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 471729.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "08f9576ceaa5c9ebb96d737266228995bc7b6f7b",
          "message": "Merge pull request #912 from LoveDaisy/goal/compute-linked-lamp-sky-and-observer-distance-st\n\nCompute linked Lamp sky and observer distance statistics",
          "timestamp": "2026-12-27T21:40:24+08:00",
          "tree_id": "3eb8160aa7576e0827923b06a2b5cc9d2b1b79ec",
          "url": "https://github.com/LoveDaisy/Lumice/commit/08f9576ceaa5c9ebb96d737266228995bc7b6f7b"
        },
        "date": 1798379072870,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 694642.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 680746.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 771729,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 639150.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "ef2468ab5b243076ac469a4fd56534164165c031",
          "message": "Merge pull request #917 from LoveDaisy/goal/clarify-linear-sky-blur-near-sun-grazing\n\nClarify linear sky blur near Sun grazing",
          "timestamp": "2026-12-27T21:58:13+08:00",
          "tree_id": "1f748fedba14268291200db86457e8a7d28e91bc",
          "url": "https://github.com/LoveDaisy/Lumice/commit/ef2468ab5b243076ac469a4fd56534164165c031"
        },
        "date": 1798380198745,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 707004.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 681775.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 691072.2,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 426291.3,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "deace04887b9b607d76a2338761e0c26e89a39f7",
          "message": "Merge pull request #913 from LoveDaisy/goal/recover-direct-lamp-energy-in-crystal-mixtures\n\nRecover direct Lamp energy in crystal mixtures",
          "timestamp": "2026-12-27T22:20:16+08:00",
          "tree_id": "97174f3e0ef704f67f446266ac4f5e6db31bda17",
          "url": "https://github.com/LoveDaisy/Lumice/commit/deace04887b9b607d76a2338761e0c26e89a39f7"
        },
        "date": 1798381585468,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 771781.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 734408.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 690340.9,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 427621.8,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "385bad59b2fe29ae8a681cb4529516070a07a185",
          "message": "Merge pull request #921 from LoveDaisy/goal/avoid-unused-cuda-continuation-and-staging-alloc\n\nAvoid unused CUDA continuation and staging allocations",
          "timestamp": "2026-12-27T23:06:50+08:00",
          "tree_id": "1ca81bc322d4c25baf0f50426c93c14ee403077f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/385bad59b2fe29ae8a681cb4529516070a07a185"
        },
        "date": 1798384284931,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 656103.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 734014,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 519255.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 434011.2,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "fd16917aeeca8aee715f1732ada20d4a92cfa376",
          "message": "Merge pull request #919 from LoveDaisy/goal/stream-complete-selected-lamp-contributions-with\n\nStream complete selected Lamp contributions with bounded memory",
          "timestamp": "2026-12-27T23:27:39+08:00",
          "tree_id": "6a364e10fb0326c342f26478a5b20113dfd3d7b0",
          "url": "https://github.com/LoveDaisy/Lumice/commit/fd16917aeeca8aee715f1732ada20d4a92cfa376"
        },
        "date": 1798385725583,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 743317.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 678639.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 482522.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 477064,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0a3984263a4bc83d07b96c950dd74b27874de993",
          "message": "Merge pull request #914 from LoveDaisy/goal/trace-finite-distance-lamp-outline-geometry\n\nTrace finite-distance Lamp outline geometry",
          "timestamp": "2026-12-28T00:06:00+08:00",
          "tree_id": "8c9e6ef9c3ba901710856e8062f7314930fe3f8d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0a3984263a4bc83d07b96c950dd74b27874de993"
        },
        "date": 1798387728678,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 899510.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 677321,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 676371.3,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 477790.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "77bef50cd0ed0fd90c447a72ce10c3f094b4af9e",
          "message": "Merge pull request #918 from LoveDaisy/goal/unify-signed-zero-lamp-atlas-seam-bins\n\nFix exact signed-zero Lamp atlas seam bins",
          "timestamp": "2026-12-28T00:47:16+08:00",
          "tree_id": "021d932774faced4074604b7ffc955a5eca999f3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/77bef50cd0ed0fd90c447a72ce10c3f094b4af9e"
        },
        "date": 1798390196682,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 975210.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 735835.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 483539.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 501682.9,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6973P-C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "83d0d69b0ce6be8d16616e8db625f4be282aa255",
          "message": "Merge pull request #920 from LoveDaisy/goal/restore-seeded-replay-after-cached-gaussian-draw\n\nRestore fixed-seed replay after Gaussian sampling",
          "timestamp": "2026-12-28T01:52:38+08:00",
          "tree_id": "474fd97a23abd497dd974275445b736e1d8e3bc5",
          "url": "https://github.com/LoveDaisy/Lumice/commit/83d0d69b0ce6be8d16616e8db625f4be282aa255"
        },
        "date": 1798394103657,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 827191.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 737179.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 518223.1,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 476477.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "e43389ba62ff0f3d671b4430ce264b1f95e789c4",
          "message": "Merge pull request #922 from LoveDaisy/ci/rebalance-macos-e2e-slow\n\nci: rebalance macOS e2e-slow legs, add ccache, and gate Phase 2 perf to push",
          "timestamp": "2026-12-29T17:31:00+08:00",
          "tree_id": "42457e2031961d6bfd64bc908ab9907b47db77e8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e43389ba62ff0f3d671b4430ce264b1f95e789c4"
        },
        "date": 1798536968538,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 672096.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 680803,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 531821.2,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 645661.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "a06f7ca2c8284b0a312f7073b17e2f155d281e71",
          "message": "Merge pull request #923 from LoveDaisy/workflow/remove-inner-and-slim-local-verification\n\nworkflow: retire test.sh inner and simplify local verification policy",
          "timestamp": "2026-12-29T17:45:03+08:00",
          "tree_id": "3aa690bee552b44c3ab0dbb97b033b8b19c68bff",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a06f7ca2c8284b0a312f7073b17e2f155d281e71"
        },
        "date": 1798537682124,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 708163.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 679684,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 436508.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 425377.9,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "70909881772e50d85294089a7ddf7e9a418684a2",
          "message": "Merge pull request #924 from LoveDaisy/goal/fix-off-by-one-continuation-drop-in-dual-layer-m\n\nFix off-by-one continuation drop in dual-layer max_hits=1 Sun",
          "timestamp": "2026-12-29T19:07:12+08:00",
          "tree_id": "497b2d757929eb1999671da24d8fad61e1e092ff",
          "url": "https://github.com/LoveDaisy/Lumice/commit/70909881772e50d85294089a7ddf7e9a418684a2"
        },
        "date": 1798542620353,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 755923.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 678535.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 511872.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 396252,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "1b6f0fb5b08339c7fa1fb191f5bf7b6bcc05cf74",
          "message": "Merge pull request #926 from LoveDaisy/goal/restore-direct-lamp-energy-for-parry-pyramid-and\n\nRestore direct Lamp energy for Parry, pyramid, and random crystals",
          "timestamp": "2026-12-29T19:45:15+08:00",
          "tree_id": "2734ea936d978122bc5530c60f35d12d141461fc",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1b6f0fb5b08339c7fa1fb191f5bf7b6bcc05cf74"
        },
        "date": 1798545362498,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 924939.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 678320.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 561505,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 597912.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "a52cb22f5de435e8c05e20f45563f0d9a8b17f9a",
          "message": "Merge pull request #927 from LoveDaisy/ci/register-parity-cold-metal-and-drain-timeout\n\nci: register parity cold-Metal warm-up baselines and widen drain timeout",
          "timestamp": "2026-12-29T20:03:49+08:00",
          "tree_id": "746a8a7b36f1572a849c130063844c9e8d7fde12",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a52cb22f5de435e8c05e20f45563f0d9a8b17f9a"
        },
        "date": 1798546013568,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 681533.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 674063.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 688541.3,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 397044.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "e73d439c50de015bd7d18dd535241215f29f90ab",
          "message": "Merge pull request #928 from LoveDaisy/ci/metal-session-warmup-fixture\n\nci: isolate macOS Metal warm-up in a session fixture and prune cold-start registry entries",
          "timestamp": "2026-12-29T20:56:25+08:00",
          "tree_id": "72627b8fa888bf8e1f89d3edd1aa9aed99ec7f3f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e73d439c50de015bd7d18dd535241215f29f90ab"
        },
        "date": 1798549209237,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 818604.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 679603.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 684130.5,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 442003.9,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "db938c5ba8a6356f4ecdecda3109ef99e34558cf",
          "message": "Merge pull request #929 from LoveDaisy/ci/enforce-linear-pr-history\n\nci: enforce linear rebase-only PR history in CI and local merge hooks",
          "timestamp": "2026-12-29T21:07:30+08:00",
          "tree_id": "46e071b1f58fd2d10450311901706d7522f09441",
          "url": "https://github.com/LoveDaisy/Lumice/commit/db938c5ba8a6356f4ecdecda3109ef99e34558cf"
        },
        "date": 1798549827256,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 467574.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 734433.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 482921.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 398730,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "91fb10ee359a4e9c35947afd26f328581e92cb28",
          "message": "Merge pull request #925 from LoveDaisy/goal/add-lamp-outline-overlay-to-analyze-gui\n\nAdd Lamp Outline overlay to Analyze GUI",
          "timestamp": "2026-12-29T21:25:28+08:00",
          "tree_id": "bf0e1d495d38cb9eabea90315c8384ee79480fa3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/91fb10ee359a4e9c35947afd26f328581e92cb28"
        },
        "date": 1798550921471,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 644711.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 676172.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 527596.8,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 506508,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "a287ad869d49f4fd8f1529a8b78398196f1848a0",
          "message": "Merge pull request #930 from LoveDaisy/goal/cut-release-5-2-3\n\nCut release 5.2.3",
          "timestamp": "2026-12-29T21:56:20+08:00",
          "tree_id": "b48ae272993202d6bdabb366fb53853aa30d543b",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a287ad869d49f4fd8f1529a8b78398196f1848a0"
        },
        "date": 1798552754382,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 666902.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 679699,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 737273.1,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6973P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 475225.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "15060a7872a13539e7b406e527c94402b22bbc5b",
          "message": "Merge pull request #931 from LoveDaisy/ci/slim-metal-cold-start-e2e\n\nci(test): hoist Metal session warm-up and cut redundant cold-start subprocesses",
          "timestamp": "2026-12-29T23:35:29+08:00",
          "tree_id": "ac331e2ce0c257832cb3f6087d74c4982661a25d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/15060a7872a13539e7b406e527c94402b22bbc5b"
        },
        "date": 1798558687239,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 691953.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 679670,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 481751.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 622114.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "1df569497a70845a3538fe62508be0dcec70d57c",
          "message": "Merge pull request #932 from LoveDaisy/goal/aggressively-trim-redundant-slow-e2e-cases-in-te\n\nAggressively trim redundant slow E2E cases in test_divergent_light_parity.py",
          "timestamp": "2026-12-30T00:25:47+08:00",
          "tree_id": "ef6a754c9aefb9544427f5c14fbd3aa7b0fe0e91",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1df569497a70845a3538fe62508be0dcec70d57c"
        },
        "date": 1798561718026,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 745513.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 734438.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 435752.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 598689.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "2f55a652c4a112e2192945f1d559060b8e8475a6",
          "message": "Merge pull request #933 from LoveDaisy/goal/move-metal-throughput-tracking-to-bench-ipo-gh-p\n\nMove Metal throughput tracking to bench-ipo gh-pages and retire CI Phase 2",
          "timestamp": "2026-12-30T01:00:44+08:00",
          "tree_id": "60b7d1018c658c1b3de57882431cf87a320b5086",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2f55a652c4a112e2192945f1d559060b8e8475a6"
        },
        "date": 1798563867890,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 796698.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 677297.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 482801.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 476851.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "6f6912c78b317a462daa85aaa583a88f98382313",
          "message": "Merge pull request #934 from LoveDaisy/goal/run-globe-far-side-parity-in-process-to-avoid-co\n\nRun globe far-side parity in-process to avoid cold Metal CLI startup",
          "timestamp": "2026-12-30T01:36:11+08:00",
          "tree_id": "89c0abe71ad556fbf3083bcd9971ff7daa059ed2",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6f6912c78b317a462daa85aaa583a88f98382313"
        },
        "date": 1798565942847,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 670867.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 735781.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 481870.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 471273.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0db913308b4353ac23d09701d9061ab6807fb51a",
          "message": "Merge pull request #939 from LoveDaisy/goal/fix-gui-analyze-doc-facts-and-deduplicate-analyz\n\nFix GUI/Analyze doc facts and deduplicate Analyze prose (EN/ZH)",
          "timestamp": "2026-12-30T09:24:59+08:00",
          "tree_id": "0fc5ed63c51564f0e68fd5f2d32ec2ecd0fa36c1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0db913308b4353ac23d09701d9061ab6807fb51a"
        },
        "date": 1798594129799,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 664232.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 735776,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 551301.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 397253.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "f73123290851acc31ae1a6392204cf74114d5cad",
          "message": "Merge pull request #940 from LoveDaisy/goal/fix-factual-errors-and-drift-in-configuration-do\n\nFix factual errors and drift in configuration docs (EN/ZH)",
          "timestamp": "2026-12-30T09:36:24+08:00",
          "tree_id": "a9c4d6c6569957062a48142cc67db3c910ac5894",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f73123290851acc31ae1a6392204cf74114d5cad"
        },
        "date": 1798594739156,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 925188.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 678507.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 517304.9,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 507083.4,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "b1a98e4cbd0a33945de74a1d6bde3a101326254a",
          "message": "Merge pull request #941 from LoveDaisy/goal/fix-factual-errors-across-landing-pages-and-user\n\nFix factual errors across landing pages and user manual (EN/ZH)",
          "timestamp": "2026-12-30T09:50:09+08:00",
          "tree_id": "24fdbbda78d0e8f23aa996c6670405fac22d0cc1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b1a98e4cbd0a33945de74a1d6bde3a101326254a"
        },
        "date": 1798595621367,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 668167.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 677408.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 687761.1,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 647904,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0373f466f18b9f11bc64e83f40ed35c92b41da8b",
          "message": "Merge pull request #942 from LoveDaisy/goal/consolidate-presenter-test-boundary-analyze-help\n\nConsolidate presenter test boundary, Analyze helpers, and quick scope",
          "timestamp": "2026-12-30T10:04:26+08:00",
          "tree_id": "f58f8630ed6366e249b5ea6b602a4e43b5638fa3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0373f466f18b9f11bc64e83f40ed35c92b41da8b"
        },
        "date": 1798596433255,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 665150.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 679753.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 555266.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 473507.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "5823a5503335cab666daa352e9db8c4fa8624c7a",
          "message": "Merge pull request #943 from LoveDaisy/goal/fix-cli-config-error-reporting-ray-num-validatio\n\nFix CLI config error reporting, ray_num validation, and help text",
          "timestamp": "2026-12-30T10:42:32+08:00",
          "tree_id": "feddc3aa9f607a66d9e56d041442f0671b926f5c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/5823a5503335cab666daa352e9db8c4fa8624c7a"
        },
        "date": 1798598787878,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 716517.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 735822.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 561596.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 476879,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "99182b5a18188b90beb06c3e58766329a7252785",
          "message": "Merge pull request #944 from LoveDaisy/goal/add-fast-pytest-mechanical-guard-for-doc-json-bl\n\nAdd fast pytest mechanical guard for doc JSON blocks and constants",
          "timestamp": "2026-12-30T11:12:08+08:00",
          "tree_id": "fd6cd05a2e051d934111725a1e61424b433262ee",
          "url": "https://github.com/LoveDaisy/Lumice/commit/99182b5a18188b90beb06c3e58766329a7252785"
        },
        "date": 1798600570147,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 634158.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 679625,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 485590,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 431628.2,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "21911e40ddbca2947c1391308f12ca22520105fc",
          "message": "Merge pull request #945 from LoveDaisy/goal/sync-post-943-cli-doc-notes-and-guard-faq-json-b\n\nSync post-#943 CLI doc notes and guard FAQ JSON blocks",
          "timestamp": "2026-12-30T11:36:02+08:00",
          "tree_id": "bea80ebde509f171bb15fac97484547e9f0fc497",
          "url": "https://github.com/LoveDaisy/Lumice/commit/21911e40ddbca2947c1391308f12ca22520105fc"
        },
        "date": 1798601982011,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 692445.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 679677.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 692947,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 610441.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "1144bbf200582a207d6c5332e8a5e687bb499692",
          "message": "Merge pull request #946 from LoveDaisy/goal/refactor-analyzeruntime-onto-unified-derivedquer\n\nRefactor AnalyzeRuntime onto unified DerivedQueryNode model",
          "timestamp": "2026-12-30T12:39:44+08:00",
          "tree_id": "31ea36774e2c1135f081ee8336441c69d8f3be22",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1144bbf200582a207d6c5332e8a5e687bb499692"
        },
        "date": 1798605775675,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 570948.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 679630.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 568039.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 365959.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "4129b3e5f03c4e1a7846e25b317ae1675034ed70",
          "message": "Merge pull request #947 from LoveDaisy/goal/expose-scene-backed-spatial-lamp-query-c-api-in\n\nExpose scene-backed spatial Lamp query C API in lumice_query.h",
          "timestamp": "2026-12-30T13:41:46+08:00",
          "tree_id": "008755b1ff32037a5dc29d5a235b76c131b131a9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/4129b3e5f03c4e1a7846e25b317ae1675034ed70"
        },
        "date": 1798609543551,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 797991,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 735585.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 776996.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 461604.2,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0937529995c6acb2704b3b9c21baba494ad726db",
          "message": "Merge pull request #948 from LoveDaisy/goal/unify-analyze-sky-raster-layout-and-capability-d\n\nUnify Analyze sky raster layout and capability-driven Inspector shell",
          "timestamp": "2026-12-30T14:59:44+08:00",
          "tree_id": "423a1b8e4d99d41379e451936d0c601c396b1f9b",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0937529995c6acb2704b3b9c21baba494ad726db"
        },
        "date": 1798614155467,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 723399.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 680284.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 631940,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6973P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 398341,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "1883014152dc800ddd2fa8495157e52af2c2d4f7",
          "message": "Merge pull request #949 from LoveDaisy/goal/wire-selected-lamp-mc-sky-preview-into-analyze\n\nWire selected Lamp MC sky preview into Analyze",
          "timestamp": "2026-12-30T17:27:40+08:00",
          "tree_id": "f727b190ea992f1e8c7442d27dc956d0ef5173f6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1883014152dc800ddd2fa8495157e52af2c2d4f7"
        },
        "date": 1798623103632,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 670428.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 680891.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 538765.2,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 394263.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "af6754bd8e9501e31619b1e7963e74088b82ba66",
          "message": "Merge pull request #950 from LoveDaisy/goal/add-implot-lamp-distance-profile-and-brushing-in\n\nAdd ImPlot Lamp distance profile and brushing in Inspector",
          "timestamp": "2026-12-30T19:04:16+08:00",
          "tree_id": "7b4185e929d9370ced5d36f53d95d8ce1958d30f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/af6754bd8e9501e31619b1e7963e74088b82ba66"
        },
        "date": 1798628833707,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 612235.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 677115.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 690999.5,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 506786.5,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "96402e69fb857ee156fff9b035a8fc95e79a9c08",
          "message": "Merge pull request #951 from LoveDaisy/goal/expose-lamp-distance-extent-and-256x128-sky-grid\n\nExpose Lamp distance extent and 256x128 sky grid",
          "timestamp": "2027-01-01T00:03:17+08:00",
          "tree_id": "a279c3a90bb4ad38b24bf80b5b44fe54e17c75b4",
          "url": "https://github.com/LoveDaisy/Lumice/commit/96402e69fb857ee156fff9b035a8fc95e79a9c08"
        },
        "date": 1798733229497,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 914502.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 678529.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 538110.7,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 420975.8,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "fd74d5e81ba921455cf26ae0512fb621ac986108",
          "message": "Merge pull request #952 from LoveDaisy/goal/align-lamp-inspector-ux-whole-sky-scope-adaptive\n\nAlign Lamp Inspector UX, Whole-Sky scope, adaptive bins, and smooth 256x128 preview",
          "timestamp": "2027-01-01T01:47:42+08:00",
          "tree_id": "bb6fd8aca8402fc1eda3f2dfe67b084b098bf0b3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/fd74d5e81ba921455cf26ae0512fb621ac986108"
        },
        "date": 1798739462960,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 654974.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 735773.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 776949.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 594742.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "87af459bcf243e132701d79593ef53a9d87adcb3",
          "message": "Merge pull request #953 from LoveDaisy/goal/keep-lamp-distance-profiles-independent-of-range\n\nKeep Lamp distance profiles independent of range filters",
          "timestamp": "2027-01-01T03:30:19+08:00",
          "tree_id": "b231cadeb51efda65006a32610f1389f5133a3da",
          "url": "https://github.com/LoveDaisy/Lumice/commit/87af459bcf243e132701d79593ef53a9d87adcb3"
        },
        "date": 1798745641569,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 791259.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 735617.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 477706,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 397858.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "a02fd98b36e47ebd64e2a08d94f64c0d27afaa4c",
          "message": "Merge pull request #958 from LoveDaisy/goal/stabilize-lamp-path-selection-and-clarify-outlin\n\nStabilize Lamp path selection and clarify outline legends",
          "timestamp": "2027-01-01T06:59:50+08:00",
          "tree_id": "73b9105d085d331dd6546ee4d75f38e41959b1cb",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a02fd98b36e47ebd64e2a08d94f64c0d27afaa4c"
        },
        "date": 1798758142192,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 966922.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 679473.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 524139.1,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 475698.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "6bae9a1732430b88fb5439a40aae33512de0fcf3",
          "message": "Merge pull request #959 from LoveDaisy/goal/extend-street-lamp-distance-controls-to-kilometr\n\nExtend street lamp distance controls to kilometre scales",
          "timestamp": "2027-01-01T07:33:43+08:00",
          "tree_id": "4d8b7dbd7baa148070a09de53dc431b6da67fd2f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6bae9a1732430b88fb5439a40aae33512de0fcf3"
        },
        "date": 1798760207997,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 618648.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 679696.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 564516.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 618609.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "27f32b19014497a68db03d74aefd45fc613e23e7",
          "message": "Merge pull request #960 from LoveDaisy/goal/keep-lamp-inspector-open-across-repeated-analysi\n\nKeep Lamp Inspector open across repeated analysis runs",
          "timestamp": "2027-01-01T08:20:30+08:00",
          "tree_id": "1e0674adf83f2ad1d969efcb6b221f5ae75947b8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/27f32b19014497a68db03d74aefd45fc613e23e7"
        },
        "date": 1798762994724,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 660547.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 735813.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 690394.9,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 509519.4,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6973P-C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "3695c7bcc2b2d080f895c4f60ccd7dbb80632512",
          "message": "Merge pull request #961 from LoveDaisy/goal/document-gui-automation-input-troubleshooting\n\nDocument GUI automation input troubleshooting",
          "timestamp": "2027-01-01T09:17:19+08:00",
          "tree_id": "5ff2150ceba55b9d0419e53449ed0b1c0e6a8f44",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3695c7bcc2b2d080f895c4f60ccd7dbb80632512"
        },
        "date": 1798766384842,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 667903.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 678401.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 551130.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 469025.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "00dd2eeb6d3e21392b07644816e18a90d253a6da",
          "message": "Merge pull request #962 from LoveDaisy/goal/prevent-gui-startup-from-clobbering-user-logs\n\nPrevent GUI startup from clobbering user logs",
          "timestamp": "2027-01-01T10:09:52+08:00",
          "tree_id": "8215446370a0ba2b99fb94cd50612869478c113d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/00dd2eeb6d3e21392b07644816e18a90d253a6da"
        },
        "date": 1798769569534,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 760579.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 678576.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 483323.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 475400.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "378bf5734431c918df54533f43edf9e2186c8fc6",
          "message": "Merge pull request #963 from LoveDaisy/goal/enable-direct-distance-sweeping-with-comparable\n\nEnable direct distance sweeping with comparable Lamp heatmaps",
          "timestamp": "2027-01-01T10:31:08+08:00",
          "tree_id": "c9a207e15ed15d6cb22ecea6fe121a4d4d323ef9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/378bf5734431c918df54533f43edf9e2186c8fc6"
        },
        "date": 1798770841877,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 705923.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 678406.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 742665.8,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6973P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 393541.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "51b488a7c870a402a2a116f7b2cce88f42312d2b",
          "message": "Merge pull request #964 from LoveDaisy/goal/bound-lamp-path-analysis-and-correct-random-orie\n\nBound Lamp path analysis and correct Random orientation handling",
          "timestamp": "2027-01-01T14:43:57+08:00",
          "tree_id": "f9f342576620d9aced16da13a52fe7b8e857e847",
          "url": "https://github.com/LoveDaisy/Lumice/commit/51b488a7c870a402a2a116f7b2cce88f42312d2b"
        },
        "date": 1798786074672,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 710319.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 737189.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 770803.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 475660.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "eee4bce77dd6f34758e7bc6b5176999ce933e793",
          "message": "Merge pull request #965 from LoveDaisy/goal/preserve-lamp-inspection-and-uninterrupted-roi-g\n\nPreserve Lamp inspection and ROI gesture ownership across changes",
          "timestamp": "2027-01-01T15:27:29+08:00",
          "tree_id": "ccc04a04ba809f70a8e0d1ccdba54da1789bb8a5",
          "url": "https://github.com/LoveDaisy/Lumice/commit/eee4bce77dd6f34758e7bc6b5176999ce933e793"
        },
        "date": 1798788625838,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 670108,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 679539.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 529798.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 509337.9,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6973P-C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "204afe6360efcfbef60ae8676918d0dbd145d893",
          "message": "Merge pull request #966 from LoveDaisy/goal/distinguish-lamp-distance-selections-and-simplif\n\nClarify Lamp distance selections and simplify uncertainty display",
          "timestamp": "2027-01-01T16:01:50+08:00",
          "tree_id": "22c11e0c70933c5d1df320062f9cdff70cee352a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/204afe6360efcfbef60ae8676918d0dbd145d893"
        },
        "date": 1798790682207,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 970460.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 680864.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 583303.8,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 395409.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0d159632814bb33ffc052703a795da05884015e8",
          "message": "Merge pull request #968 from LoveDaisy/goal/clarify-kilometre-scale-lamp-geometry-and-beam-i\n\nClarify kilometre-scale lamp geometry and beam illustrations",
          "timestamp": "2027-01-01T16:58:55+08:00",
          "tree_id": "be2a064b0cf2e6fcb829edd22f53de13f19c2052",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0d159632814bb33ffc052703a795da05884015e8"
        },
        "date": 1798794223359,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 855199.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 679650.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 483537.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 428888.4,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "20f0fbff551a67b7dce4ee6721234ded7bca0928",
          "message": "Merge pull request #967 from LoveDaisy/goal/keep-lamp-sky-visible-and-clarify-analysis-statu\n\nKeep Lamp sky visible and clarify analysis status",
          "timestamp": "2027-01-01T17:52:44+08:00",
          "tree_id": "ff3b7c2f0ce704cc1a1aa360d604c894c03ad32c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/20f0fbff551a67b7dce4ee6721234ded7bca0928"
        },
        "date": 1798797344112,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 745427.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 734406.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 688224.1,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 654422.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "d54e894e5476ffac6de21868eb195ebeab6695df",
          "message": "Merge pull request #969 from LoveDaisy/goal/add-render-rays-clean-examples-and-bundle-into-r\n\nAdd render --rays, clean examples, and bundle into releases",
          "timestamp": "2027-01-02T03:09:10+08:00",
          "tree_id": "f10b055eae11a3ac01d35296810268ec4052a913",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d54e894e5476ffac6de21868eb195ebeab6695df"
        },
        "date": 1798830734515,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 755131.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 680871.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 749984.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 420750.8,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "8eea5918fe9ffec6e3fb0425536021b01eced6a5",
          "message": "Merge pull request #970 from LoveDaisy/goal/overhaul-user-manual-prebuilt-path-concepts-and\n\nOverhaul user manual: prebuilt path, concepts, and Recipe 3",
          "timestamp": "2027-01-02T03:40:57+08:00",
          "tree_id": "27d037fe1f93995d81736858ac2e87a45539a9da",
          "url": "https://github.com/LoveDaisy/Lumice/commit/8eea5918fe9ffec6e3fb0425536021b01eced6a5"
        },
        "date": 1798832641981,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 862377.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 680918,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 724407.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 442320.1,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "b379cf54e138b7ee1cae38a5aa08a01ddb3102a0",
          "message": "Merge pull request #971 from LoveDaisy/goal/add-3d-spatial-density-and-box-brushing-to-lamp\n\nAdd 3D spatial density and box brushing to Lamp Inspector",
          "timestamp": "2027-01-02T03:55:34+08:00",
          "tree_id": "8094f87c5780a7bcdc0f7673d9202386d8b005b1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b379cf54e138b7ee1cae38a5aa08a01ddb3102a0"
        },
        "date": 1798833504647,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 832053.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 677243,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 480747.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 437144.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "42fd55bf8781e13ceb84277a9ab55aa006fc5e47",
          "message": "Merge pull request #972 from LoveDaisy/goal/add-lamp-sample-picking-and-3d-crystal-inspectio\n\nAdd Lamp sample picking and 3D crystal inspection",
          "timestamp": "2027-01-02T05:05:17+08:00",
          "tree_id": "7d81146c2b783a48e76dd6bc273978cd4c92536e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/42fd55bf8781e13ceb84277a9ab55aa006fc5e47"
        },
        "date": 1798837781031,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 684830.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 678444.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 436434.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 464752.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "44610de65f5f019bb62dd4899e39a3a5e39ac272",
          "message": "Merge pull request #973 from LoveDaisy/goal/fix-lamp-eye-view-projection-sign-and-bare-imgui\n\nFix Lamp Eye-view projection sign and bare-ImGui binary diff crash",
          "timestamp": "2027-01-02T06:08:16+08:00",
          "tree_id": "64dc1f75659aa80e06cf1a0aa82e5d3be8888e0a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/44610de65f5f019bb62dd4899e39a3a5e39ac272"
        },
        "date": 1798841526081,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 856474.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 735780.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 523127.3,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 389531.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "1544b4a4d04859a56949e1a84cb2b94a999cf682",
          "message": "Merge pull request #974 from LoveDaisy/goal/rewrite-analyze-manual-ch-06-and-regenerate-all\n\ndocs: rewrite Analyze manual ch.06 and regenerate v5.3.0 figures",
          "timestamp": "2027-01-02T08:37:07+08:00",
          "tree_id": "17cf11ab37103d11602c74b40ecac22d55576fed",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1544b4a4d04859a56949e1a84cb2b94a999cf682"
        },
        "date": 1798850422141,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 697163.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 681994.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 484044.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 510487,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "9f39ce10612bc82d484b99ca8ad427eaa5e177d7",
          "message": "Merge pull request #975 from LoveDaisy/goal/polish-lamp-inspector-layout-sample-pane-and-out\n\nPolish Lamp Inspector layout, sample pane, and outline clarity",
          "timestamp": "2027-01-02T10:02:40+08:00",
          "tree_id": "25aac72e1961fbf66b52349585551112d2e9a198",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9f39ce10612bc82d484b99ca8ad427eaa5e177d7"
        },
        "date": 1798855562038,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 811228.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 683190.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 565546.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 395729.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "54ab2a073bd505191dd3637cb909ae823b21e37a",
          "message": "Merge pull request #976 from LoveDaisy/goal/fix-3d-density-orbit-drag-direction-and-unify-in\n\nFix 3D Density orbit drag direction and unify Inspector default size",
          "timestamp": "2027-01-02T11:44:13+08:00",
          "tree_id": "51676017687ebc9b42f66d211abd1b9f23757327",
          "url": "https://github.com/LoveDaisy/Lumice/commit/54ab2a073bd505191dd3637cb909ae823b21e37a"
        },
        "date": 1798861633594,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 734925.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 680758.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 686192.5,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 469391,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "8211e487c24a47ecbdf22de0e71905fb9fe33a0f",
          "message": "Merge pull request #977 from LoveDaisy/goal/refresh-five-lamp-analyze-documentation-figures\n\ndocs: refresh five Lamp Analyze figures for polished UI",
          "timestamp": "2027-01-02T12:14:49+08:00",
          "tree_id": "23e3ff2a7f94b354dfba5922843f6e08d858382a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/8211e487c24a47ecbdf22de0e71905fb9fe33a0f"
        },
        "date": 1798863478211,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 639469.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 680835.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 561674.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 459846.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "75882e67c90ae9ac852d6ef162abf0600850cf05",
          "message": "Merge pull request #978 from LoveDaisy/goal/cut-release-5-3-0\n\nCut release 5.3.0",
          "timestamp": "2027-01-02T12:33:35+08:00",
          "tree_id": "371607d11950196a1e271804b67aeadc4a367eec",
          "url": "https://github.com/LoveDaisy/Lumice/commit/75882e67c90ae9ac852d6ef162abf0600850cf05"
        },
        "date": 1798864660872,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 708834.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 735677.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 475502.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 393908.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "15fd6762b658d91207b2048c8b8756449eb6bb99",
          "message": "Merge pull request #979 from LoveDaisy/goal/allow-bundled-examples-and-quickstart-in-windows\n\nAllow bundled examples and QUICKSTART in Windows package check",
          "timestamp": "2027-01-02T13:14:58+08:00",
          "tree_id": "87996bc60843209ca5b140a18fb2e6f5a77375ae",
          "url": "https://github.com/LoveDaisy/Lumice/commit/15fd6762b658d91207b2048c8b8756449eb6bb99"
        },
        "date": 1798867059141,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 784042.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 682066.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 539548.4,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 450133.2,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "97956004f12baaf26f60a798ea638246989a551e",
          "message": "Merge pull request #981 from LoveDaisy/goal/prune-obsolete-scripts-unasserted-gui-captures-a\n\nPrune obsolete scripts, unasserted GUI captures, and add anti-bloat rules",
          "timestamp": "2027-01-02T17:30:54+08:00",
          "tree_id": "cdc587a9a55ba30551b9a97d5bc2732736060c62",
          "url": "https://github.com/LoveDaisy/Lumice/commit/97956004f12baaf26f60a798ea638246989a551e"
        },
        "date": 1798882418818,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 873319.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 729516.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 720629.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 468335.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "3bf12bcf482c12f19a598478720fc36af6caceb8",
          "message": "Merge pull request #980 from LoveDaisy/goal/remove-dead-core-code-and-share-filter-shared-h\n\nRemove dead core code and share filter_shared.h in MSL",
          "timestamp": "2027-01-02T17:57:43+08:00",
          "tree_id": "cd8bd10567b5380b2abf091ab8ba546e216b9806",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3bf12bcf482c12f19a598478720fc36af6caceb8"
        },
        "date": 1798884454047,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 607598.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 680612.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 688295.4,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 429753.4,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "e83a3486186f30d13c0cd083d437654c3d869b25",
          "message": "Merge pull request #982 from LoveDaisy/goal/consolidate-lumice-scene-c-abi-onto-canonical-co\n\nConsolidate LUMICE_Scene C ABI onto canonical Core JSON",
          "timestamp": "2027-01-02T18:33:17+08:00",
          "tree_id": "df8e8f8b34d04d938a5de2c11c2e86121947f697",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e83a3486186f30d13c0cd083d437654c3d869b25"
        },
        "date": 1798886217944,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 754457.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 735768.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 476439.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 660287.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      }
    ],
    "Multi-worker Throughput": [
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "c783632e3c417579e93967446f9dfa988f7ff0ed",
          "message": "Merge pull request #873 from LoveDaisy/goal/use-discrete-gpu-and-rgba16f-for-high-res-previe\n\nUse discrete GPU and RGBA16F for high-res preview",
          "timestamp": "2026-12-24T11:34:33+08:00",
          "tree_id": "4fbd250a12c499635fdfbbd2a5d06cd6eb349344",
          "url": "https://github.com/LoveDaisy/Lumice/commit/c783632e3c417579e93967446f9dfa988f7ff0ed"
        },
        "date": 1798083455342,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 898567.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1128762.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 745699.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 649283.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "35475ecc74400a6251c1c80d9417880277723676",
          "message": "Merge pull request #874 from LoveDaisy/goal/share-gpu-orientation-and-root-parameter-packing\n\nShare GPU orientation and root parameter packing across CUDA and Metal",
          "timestamp": "2026-12-24T12:34:44+08:00",
          "tree_id": "72c68f18905b5d4de044b630e68b684c0d9d00f8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/35475ecc74400a6251c1c80d9417880277723676"
        },
        "date": 1798087058681,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1004176.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1072617.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 803714.3,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 599145.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "bb85a8d8d50ccbeb660a3a5161f5ca5a72a2ca16",
          "message": "Merge pull request #875 from LoveDaisy/goal/unify-projected-triangle-entry-for-generated-and\n\nUnify projected triangle entry for generated and continued GPU rays",
          "timestamp": "2026-12-24T14:17:44+08:00",
          "tree_id": "60742324698721a0e2428026aa8d41e8eb6cce1c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/bb85a8d8d50ccbeb660a3a5161f5ca5a72a2ca16"
        },
        "date": 1798093265944,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1038716.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1072309.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 871269.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 640010.6,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "b5031e07779fdf0d4c9eb337743a0d75fcf96050",
          "message": "Merge pull request #876 from LoveDaisy/goal/separate-finite-distance-sampling-eligibility-fr\n\nSeparate finite-distance sampling eligibility from GPU parameter packing",
          "timestamp": "2026-12-24T17:35:52+08:00",
          "tree_id": "b6680cbd0327eb2a64e9e8dcc2ae8d09803d03b0",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b5031e07779fdf0d4c9eb337743a0d75fcf96050"
        },
        "date": 1798105132249,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 916598.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1065924.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 862043.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 648804.4,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "08d9d7d27dd8ff41093ed41611ef1b20befb0792",
          "message": "Merge pull request #877 from LoveDaisy/goal/share-gpu-renderer-plane-layout-across-session-s\n\nShare GPU renderer plane layout across session setup and readback",
          "timestamp": "2026-12-24T18:46:47+08:00",
          "tree_id": "72fd78ef891a6ec5058a5b49a0db7aaf14720e2c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/08d9d7d27dd8ff41093ed41611ef1b20befb0792"
        },
        "date": 1798109445896,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1068412.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1066679.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 871213.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 604409.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "3d3e19c1ae09d26917b68ffea276e0a8b89309ec",
          "message": "Merge pull request #878 from LoveDaisy/goal/isolate-metal-session-preparation-from-retained\n\nIsolate Metal session preparation from retained accumulation and resource lifetime",
          "timestamp": "2026-12-24T20:27:53+08:00",
          "tree_id": "e09dff72931a145c1585621ab45d6295c276a09c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3d3e19c1ae09d26917b68ffea276e0a8b89309ec"
        },
        "date": 1798115467592,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 934331.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1071655.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 867248.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 653876.5,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "880fee53c8393639ff2f0f8165ab730bd293dbc8",
          "message": "Merge pull request #879 from LoveDaisy/goal/separate-cuda-session-setup-retained-buffers-and\n\nSeparate CUDA session setup, retained buffers and teardown responsibilities",
          "timestamp": "2026-12-24T22:12:23+08:00",
          "tree_id": "2390f6ac2ffd685859cbb3ad863433794c13512f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/880fee53c8393639ff2f0f8165ab730bd293dbc8"
        },
        "date": 1798121749222,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 914631.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1131081.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 833967.3,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 907602.4,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6973P-C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "e3357b5717c087cb8ecb528d71640a47ab03aa11",
          "message": "Merge pull request #880 from LoveDaisy/goal/unify-metal-crystal-dispatch-completion-across-g\n\nUnify Metal crystal dispatch completion across generated and continuation roots",
          "timestamp": "2026-12-24T23:34:18+08:00",
          "tree_id": "6a0d780105bdfaafa5fc5a901c80af09df36c4d5",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e3357b5717c087cb8ecb528d71640a47ab03aa11"
        },
        "date": 1798126642185,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 830654.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1072218.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 751020.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 610979.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "759cfb21642f202fdef7016230a22a4d65b92226",
          "message": "Merge pull request #881 from LoveDaisy/goal/separate-cuda-layer-execution-from-root-preparat\n\nSeparate CUDA layer execution from root preparation and completion accounting",
          "timestamp": "2026-12-25T00:49:36+08:00",
          "tree_id": "de35fd8f426ffd486191a7d08d4f66e6ab0d310e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/759cfb21642f202fdef7016230a22a4d65b92226"
        },
        "date": 1798131219612,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 966209.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1130578.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 791195.6,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 654061.9,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "c82830cf0ef0f3c364c1ca4073278d6132521c3d",
          "message": "Merge pull request #883 from LoveDaisy/goal/promote-mc-verification-primitives-and-numerical\n\nPromote MC verification primitives and numerical boundary docs",
          "timestamp": "2026-12-25T11:44:07+08:00",
          "tree_id": "4dde8216eba0686e9ebe0ba96273cb98537b0e9e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/c82830cf0ef0f3c364c1ca4073278d6132521c3d"
        },
        "date": 1798170542898,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 790265.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1072091.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1169537.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 713052.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "9dd41871743158297f811d53e04612a7c1323ded",
          "message": "Merge pull request #884 from LoveDaisy/goal/smooth-nthelementp99-quantile-to-eliminate-spars\n\nSmooth NthElementP99 quantile to eliminate sparse-scene rank jump",
          "timestamp": "2026-12-25T12:08:08+08:00",
          "tree_id": "7d6bc9968af6d2376bfb4bb70adaec08a1c06bfe",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9dd41871743158297f811d53e04612a7c1323ded"
        },
        "date": 1798171865863,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 867700.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1068990.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 876001.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 594176.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "bc3efd0958f0d9e0e6b3cc8bfc9c164683e6f0e3",
          "message": "Merge pull request #882 from LoveDaisy/goal/randomize-default-gpu-seed-across-fresh-processe\n\nRandomize default GPU seed across fresh processes",
          "timestamp": "2026-12-25T13:03:24+08:00",
          "tree_id": "dd0a456b1bd7d7c31fb589bb3714d4adb29157fb",
          "url": "https://github.com/LoveDaisy/Lumice/commit/bc3efd0958f0d9e0e6b3cc8bfc9c164683e6f0e3"
        },
        "date": 1798175179950,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 884694.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1071924.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 749783.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 596486.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "108b98b8aafdc18327b91027f3b3bb1748ff537f",
          "message": "Merge pull request #885 from LoveDaisy/goal/generalize-and-ship-full-face-sun-entry-across-c\n\nGeneralize and ship Full-Face Sun Entry across CPU, Metal, and CUDA",
          "timestamp": "2026-12-25T23:04:22+08:00",
          "tree_id": "271a8020b0778202156ca34b155d9ce4a70258ac",
          "url": "https://github.com/LoveDaisy/Lumice/commit/108b98b8aafdc18327b91027f3b3bb1748ff537f"
        },
        "date": 1798211239605,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1001028.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1058611.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1087845.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 900265.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "a8ff6be4db3e602bd19a808d951ad020d82d5e7f",
          "message": "Merge pull request #886 from LoveDaisy/goal/cut-release-5-2-2\n\nCut release 5.2.2",
          "timestamp": "2026-12-25T23:48:15+08:00",
          "tree_id": "016171332c3c8909c710dd5730c3ec558dafbe6d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a8ff6be4db3e602bd19a808d951ad020d82d5e7f"
        },
        "date": 1798214006664,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 943660.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1062674.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 745776.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 597032.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "abc7c910e604a76cbe937fd9839c30b9af48f010",
          "message": "Merge pull request #887 from LoveDaisy/goal/unify-literal-raypath-capacity-to-64-hits\n\nUnify literal raypath capacity to 64 hits",
          "timestamp": "2026-12-26T03:39:54+08:00",
          "tree_id": "bbf7d80bf575138ee63866ae29db42dbd3049743",
          "url": "https://github.com/LoveDaisy/Lumice/commit/abc7c910e604a76cbe937fd9839c30b9af48f010"
        },
        "date": 1798227834236,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1011247.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1064269.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 910299.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 656931.6,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "d7d1ff27cecf519a61f60b1605b894a3c084a7c7",
          "message": "Merge pull request #888 from LoveDaisy/goal/eliminate-cpu-long-path-storage-overflow\n\nEliminate CPU long-path storage overflow",
          "timestamp": "2026-12-26T12:13:02+08:00",
          "tree_id": "2e46ccfc69037c89ce73417cf649d1f834e80f43",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d7d1ff27cecf519a61f60b1605b894a3c084a7c7"
        },
        "date": 1798258653824,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1083244.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1070824.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 743057.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 761910.1,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "316d88ecdb440ca4137b456047d1d5fd4ff4afe8",
          "message": "Merge pull request #889 from LoveDaisy/goal/accelerate-apple-silicon-sun-tracing-while-prese\n\nAccelerate Apple Silicon Sun tracing while preserving event order",
          "timestamp": "2026-12-26T15:04:38+08:00",
          "tree_id": "f40fb6cec9c566d5689403d5c757446ee45d9fd9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/316d88ecdb440ca4137b456047d1d5fd4ff4afe8"
        },
        "date": 1798268850950,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1617605.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1081568.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 830720.6,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 898949.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "a9df25d9e0a0c49a0a17975fd17d07186db7a6fe",
          "message": "Merge pull request #890 from LoveDaisy/goal/validate-adaptive-sun-replay-and-recover-batch-t\n\nValidate adaptive Sun replay and recover batch throughput",
          "timestamp": "2026-12-26T17:01:26+08:00",
          "tree_id": "adcc7b96880c7c03941e209088d489c635e9632d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a9df25d9e0a0c49a0a17975fd17d07186db7a6fe"
        },
        "date": 1798275862146,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1871609.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1478216.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1113133.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 727135.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "ca9c818c7d5889a39363ec9e0a58f9e14ca3c001",
          "message": "Merge pull request #891 from LoveDaisy/goal/dbfea9adf3853ad2\n\nAudit current ImGui usage and deliver the first improvement in Analyze overlay commands. Trace recurring friction across",
          "timestamp": "2026-12-27T03:00:35+08:00",
          "tree_id": "9539517b27dcac86c8bf7f0579ebf18d7bbac19a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/ca9c818c7d5889a39363ec9e0a58f9e14ca3c001"
        },
        "date": 1798312005594,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1104028.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1472773.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 943846.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 879365.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "ed31aeee5135504585ee654874d3f972245f73c2",
          "message": "Merge pull request #893 from LoveDaisy/goal/fix-cuda-lamp-placement-addressing\n\nFix CUDA Lamp placement addressing",
          "timestamp": "2026-12-27T04:29:15+08:00",
          "tree_id": "5b2591a4425a682caecf17efa8a65ac51c990898",
          "url": "https://github.com/LoveDaisy/Lumice/commit/ed31aeee5135504585ee654874d3f972245f73c2"
        },
        "date": 1798317267723,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 2167339.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1366822,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1335688.8,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 791674.6,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "c892dca25dad6d8cb2704478b5f1574951bbd211",
          "message": "Merge pull request #894 from LoveDaisy/goal/keep-snapshot-pixels-valid-only-for-their-epoch\n\nfix(server): bind snapshot validity to its frozen epoch",
          "timestamp": "2026-12-27T05:42:46+08:00",
          "tree_id": "91e170546181708978801a7d05af138b781fb154",
          "url": "https://github.com/LoveDaisy/Lumice/commit/c892dca25dad6d8cb2704478b5f1574951bbd211"
        },
        "date": 1798321562028,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1936653.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1470558.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1306391.1,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6973P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 792628.9,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "3bbb4b6a56168cde3b644e2844cf1a1435fdeb67",
          "message": "Merge pull request #895 from LoveDaisy/goal/preserve-digits-in-lamp-coordinate-edits\n\nfix(gui): preserve digits in Lamp coordinate edits",
          "timestamp": "2026-12-27T07:10:25+08:00",
          "tree_id": "af7c839a2661e3f1f8cccfe4677ab22d2a8b122d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3bbb4b6a56168cde3b644e2844cf1a1435fdeb67"
        },
        "date": 1798326824317,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1630415.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1353554.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1107412.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 888756.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "4490c562b369e9479120e144fca3c3ce52e95975",
          "message": "Merge pull request #897 from LoveDaisy/goal/restore-filtered-lamp-energy-across-hit-limits\n\nRestore filtered Lamp energy across hit limits",
          "timestamp": "2026-12-27T08:46:09+08:00",
          "tree_id": "28a0c559dac1f08c258edf84acebe12a7a78ead8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/4490c562b369e9479120e144fca3c3ce52e95975"
        },
        "date": 1798332610776,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1797127.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1365965.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1009031.2,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 749485.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0efe0e491db9d95c719c359242093f3752fcd89b",
          "message": "Merge pull request #896 from LoveDaisy/goal/unify-registered-view-scalar-editing\n\nUnify registered View scalar editing",
          "timestamp": "2026-12-27T09:05:33+08:00",
          "tree_id": "139950491e434c1fbc04cf249282727291481a00",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0efe0e491db9d95c719c359242093f3752fcd89b"
        },
        "date": 1798333695711,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1110546.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1357585.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1246326.1,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6973P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 817546.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "7b20251f2676e87c5e3ab79a717a4c8b924a52a9",
          "message": "Merge pull request #899 from LoveDaisy/goal/make-metal-throughput-checks-robust-to-cpu-gains\n\nMake Metal throughput checks robust to CPU gains",
          "timestamp": "2026-12-27T10:49:05+08:00",
          "tree_id": "09373f1e03346d1045cd875efdafca56454d482e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/7b20251f2676e87c5e3ab79a717a4c8b924a52a9"
        },
        "date": 1798340089023,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 2287832.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1365424.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1404085,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 738826.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "f860e5ec18588385f211a288a25ee51c79ce9a64",
          "message": "Merge pull request #898 from LoveDaisy/goal/enable-frozen-lamp-path-discovery\n\nEnable frozen Lamp path discovery",
          "timestamp": "2026-12-27T11:18:16+08:00",
          "tree_id": "9cc06585511370c1444eb0abed19b362745c67a5",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f860e5ec18588385f211a288a25ee51c79ce9a64"
        },
        "date": 1798341932933,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1728164.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1358860.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1112771.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 898850.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "2e57c780d6aa9228947ae2f6d316363305120a68",
          "message": "Merge pull request #900 from LoveDaisy/goal/explain-unlimited-lamp-reach-in-both-editors\n\nExplain unlimited Lamp reach in both editors",
          "timestamp": "2026-12-27T11:36:26+08:00",
          "tree_id": "a708e1b0ef95b1a2df59ade465c4b06de1c1d8ef",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2e57c780d6aa9228947ae2f6d316363305120a68"
        },
        "date": 1798342757280,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1718562.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1358279.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 943715.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 1184415,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "7c2c99c39f9255d2abb8e9f805ef61322e528eaf",
          "message": "Merge pull request #901 from LoveDaisy/goal/isolate-concurrent-lamp-roundtrip-fixtures\n\nIsolate concurrent Lamp roundtrip fixtures",
          "timestamp": "2026-12-27T12:23:41+08:00",
          "tree_id": "d807f93d936fc5a4c841b0b76093fe5eebc1de49",
          "url": "https://github.com/LoveDaisy/Lumice/commit/7c2c99c39f9255d2abb8e9f805ef61322e528eaf"
        },
        "date": 1798345597902,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1429360.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1474711.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1199526.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 840687,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "6d505a6bf93c0c113dadd6c374b2673f692fa761",
          "message": "Merge pull request #902 from LoveDaisy/goal/keep-analyze-busy-until-final-results-settle\n\nKeep Analyze busy until final results settle",
          "timestamp": "2026-12-27T13:24:17+08:00",
          "tree_id": "9005145ea812d7ee02c0e0c2bc8e054bf30f46b6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6d505a6bf93c0c113dadd6c374b2673f692fa761"
        },
        "date": 1798349216388,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 2406875.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1358838.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1347902.8,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 881112.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "7d20620f8782a03579714afe6a343e2b4b0f6b70",
          "message": "Merge pull request #903 from LoveDaisy/goal/verify-selected-lamp-contributions-and-distance\n\nVerify selected Lamp contributions and distance conservation",
          "timestamp": "2026-12-27T13:59:28+08:00",
          "tree_id": "24fb98d34b6ae9504ba8c9ba50f4aa25d096c523",
          "url": "https://github.com/LoveDaisy/Lumice/commit/7d20620f8782a03579714afe6a343e2b4b0f6b70"
        },
        "date": 1798351364823,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1854448,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1362587.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1028565.4,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 747983.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "c9c18d3cb786db4a6c5e7ce4220e13a522367ab1",
          "message": "Merge pull request #904 from LoveDaisy/goal/measure-presented-preview-frames-and-accelerate\n\nMeasure presented preview frames and accelerate XYZ uploads",
          "timestamp": "2026-12-27T15:48:57+08:00",
          "tree_id": "5bcb9eec0ccb3dd6cc9a95b9f6466d8c831d6bac",
          "url": "https://github.com/LoveDaisy/Lumice/commit/c9c18d3cb786db4a6c5e7ce4220e13a522367ab1"
        },
        "date": 1798357912628,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1575493.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1364125.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1113615.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 744378.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "00086e017706d3ee75d47bfaebdc822d18b07d0c",
          "message": "Merge pull request #905 from LoveDaisy/goal/trace-sun-entry-and-exit-grazing-limits\n\nTrace Sun entry and exit grazing limits",
          "timestamp": "2026-12-27T16:41:38+08:00",
          "tree_id": "096ac0d5b730e5b2209884bab39825480aa88267",
          "url": "https://github.com/LoveDaisy/Lumice/commit/00086e017706d3ee75d47bfaebdc822d18b07d0c"
        },
        "date": 1798361288373,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 2068832.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1361994.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1443247.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 748479.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "2188006602aef7ab30802b50050c01eef7a9bcb9",
          "message": "Merge pull request #906 from LoveDaisy/goal/exclude-previously-displayed-sources-from-steady\n\nExclude previously displayed sources from steady preview throughput",
          "timestamp": "2026-12-27T17:02:18+08:00",
          "tree_id": "7449458fceb71cda758cc5994f6b9e1cd382175f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2188006602aef7ab30802b50050c01eef7a9bcb9"
        },
        "date": 1798362326255,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1875856.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1474149.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1112730.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 798904.5,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "61d6f2faf71d6e63a0e7bc530f2a88f0c0d8f5a2",
          "message": "Merge pull request #907 from LoveDaisy/goal/prevent-repeated-sun-grazing-probes-and-inflated\n\nPrevent repeated Sun grazing probes and inflated coverage counts",
          "timestamp": "2026-12-27T18:08:19+08:00",
          "tree_id": "c9c85bc3b450ae4c42b4828143848d34bd64a0d3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/61d6f2faf71d6e63a0e7bc530f2a88f0c0d8f5a2"
        },
        "date": 1798366305534,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1678797,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1362251.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1336928.9,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 750253.8,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "3401efb69932a0e08e0ad26e5136b04d0d1dcf0c",
          "message": "Merge pull request #908 from LoveDaisy/goal/capture-selected-lamp-contributions-from-real-cp\n\nCapture selected Lamp contributions from real CPU tracing",
          "timestamp": "2026-12-27T18:51:12+08:00",
          "tree_id": "a59d5a63272425401add1d24ed633631dc4925b8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3401efb69932a0e08e0ad26e5136b04d0d1dcf0c"
        },
        "date": 1798368856293,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1746165.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1475980,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1229796.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6973P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 879863.7,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "833c17bdf455aef6e618a3304719098d7253bec2",
          "message": "Merge pull request #909 from LoveDaisy/goal/improve-first-picture-and-live-drag-presentation\n\nImprove first picture and live drag presentation",
          "timestamp": "2026-12-27T19:06:33+08:00",
          "tree_id": "6ac118c5aeb1b283001e5d1393e7f25084653c24",
          "url": "https://github.com/LoveDaisy/Lumice/commit/833c17bdf455aef6e618a3304719098d7253bec2"
        },
        "date": 1798370048112,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1809607.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1362810.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1364202.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 873045.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "bbefd7f0c5ab6f83f96e01c45a769c97b8fb1457",
          "message": "Merge pull request #910 from LoveDaisy/goal/recover-actual-selected-lamp-ray-geometry-for-in\n\nRecover actual selected Lamp ray geometry for inspection",
          "timestamp": "2026-12-27T20:12:51+08:00",
          "tree_id": "e24aab0a51773acf15c6961f6df1fc71ec7e79e1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/bbefd7f0c5ab6f83f96e01c45a769c97b8fb1457"
        },
        "date": 1798373801110,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1916819.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1474646.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1355264.4,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 740244.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "dc18dc1e8176d0ffbc59d1d5102beb88d08fb23d",
          "message": "Merge pull request #911 from LoveDaisy/goal/reject-mismatched-selected-lamp-batches-before-t\n\nReject mismatched selected Lamp batches before tracing",
          "timestamp": "2026-12-27T20:29:13+08:00",
          "tree_id": "60a95ebe9413e61b1719653ba969d1a2fdf337f6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/dc18dc1e8176d0ffbc59d1d5102beb88d08fb23d"
        },
        "date": 1798375020459,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1616312.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1364570.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 951775.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 796271.7,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "d0c1168801db64ad3cbf7836751fac98be60ae23",
          "message": "Merge pull request #916 from LoveDaisy/goal/show-read-only-sun-grazing-overlays\n\nShow read-only Sun grazing overlays",
          "timestamp": "2026-12-27T21:03:04+08:00",
          "tree_id": "9a03fadac9f031846dffc3f09f0e802b20ccf56e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d0c1168801db64ad3cbf7836751fac98be60ae23"
        },
        "date": 1798377126658,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 2504659.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1364142.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1127298.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 888992.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "08f9576ceaa5c9ebb96d737266228995bc7b6f7b",
          "message": "Merge pull request #912 from LoveDaisy/goal/compute-linked-lamp-sky-and-observer-distance-st\n\nCompute linked Lamp sky and observer distance statistics",
          "timestamp": "2026-12-27T21:40:24+08:00",
          "tree_id": "3eb8160aa7576e0827923b06a2b5cc9d2b1b79ec",
          "url": "https://github.com/LoveDaisy/Lumice/commit/08f9576ceaa5c9ebb96d737266228995bc7b6f7b"
        },
        "date": 1798379080125,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1693113.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1364480.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1540183.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 1194093.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "ef2468ab5b243076ac469a4fd56534164165c031",
          "message": "Merge pull request #917 from LoveDaisy/goal/clarify-linear-sky-blur-near-sun-grazing\n\nClarify linear sky blur near Sun grazing",
          "timestamp": "2026-12-27T21:58:13+08:00",
          "tree_id": "1f748fedba14268291200db86457e8a7d28e91bc",
          "url": "https://github.com/LoveDaisy/Lumice/commit/ef2468ab5b243076ac469a4fd56534164165c031"
        },
        "date": 1798380205062,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1870598.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1367667.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1362178.9,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 790574.8,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "deace04887b9b607d76a2338761e0c26e89a39f7",
          "message": "Merge pull request #913 from LoveDaisy/goal/recover-direct-lamp-energy-in-crystal-mixtures\n\nRecover direct Lamp energy in crystal mixtures",
          "timestamp": "2026-12-27T22:20:16+08:00",
          "tree_id": "97174f3e0ef704f67f446266ac4f5e6db31bda17",
          "url": "https://github.com/LoveDaisy/Lumice/commit/deace04887b9b607d76a2338761e0c26e89a39f7"
        },
        "date": 1798381591770,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1711828,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1476427.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1361376.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 780760.1,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "385bad59b2fe29ae8a681cb4529516070a07a185",
          "message": "Merge pull request #921 from LoveDaisy/goal/avoid-unused-cuda-continuation-and-staging-alloc\n\nAvoid unused CUDA continuation and staging allocations",
          "timestamp": "2026-12-27T23:06:50+08:00",
          "tree_id": "1ca81bc322d4c25baf0f50426c93c14ee403077f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/385bad59b2fe29ae8a681cb4529516070a07a185"
        },
        "date": 1798384290739,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1758466.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1473085.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1016356.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 812480.1,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "fd16917aeeca8aee715f1732ada20d4a92cfa376",
          "message": "Merge pull request #919 from LoveDaisy/goal/stream-complete-selected-lamp-contributions-with\n\nStream complete selected Lamp contributions with bounded memory",
          "timestamp": "2026-12-27T23:27:39+08:00",
          "tree_id": "6a364e10fb0326c342f26478a5b20113dfd3d7b0",
          "url": "https://github.com/LoveDaisy/Lumice/commit/fd16917aeeca8aee715f1732ada20d4a92cfa376"
        },
        "date": 1798385731598,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1736540.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1362158,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 948930,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 884596.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0a3984263a4bc83d07b96c950dd74b27874de993",
          "message": "Merge pull request #914 from LoveDaisy/goal/trace-finite-distance-lamp-outline-geometry\n\nTrace finite-distance Lamp outline geometry",
          "timestamp": "2026-12-28T00:06:00+08:00",
          "tree_id": "8c9e6ef9c3ba901710856e8062f7314930fe3f8d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0a3984263a4bc83d07b96c950dd74b27874de993"
        },
        "date": 1798387734709,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 2277940.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1358479.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1341037.2,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 886696.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "77bef50cd0ed0fd90c447a72ce10c3f094b4af9e",
          "message": "Merge pull request #918 from LoveDaisy/goal/unify-signed-zero-lamp-atlas-seam-bins\n\nFix exact signed-zero Lamp atlas seam bins",
          "timestamp": "2026-12-28T00:47:16+08:00",
          "tree_id": "021d932774faced4074604b7ffc955a5eca999f3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/77bef50cd0ed0fd90c447a72ce10c3f094b4af9e"
        },
        "date": 1798390203192,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 2545463.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1475322.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 945989.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 940084.7,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6973P-C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "83d0d69b0ce6be8d16616e8db625f4be282aa255",
          "message": "Merge pull request #920 from LoveDaisy/goal/restore-seeded-replay-after-cached-gaussian-draw\n\nRestore fixed-seed replay after Gaussian sampling",
          "timestamp": "2026-12-28T01:52:38+08:00",
          "tree_id": "474fd97a23abd497dd974275445b736e1d8e3bc5",
          "url": "https://github.com/LoveDaisy/Lumice/commit/83d0d69b0ce6be8d16616e8db625f4be282aa255"
        },
        "date": 1798394110521,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1950301.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1480854.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1009129.7,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 897207.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "e43389ba62ff0f3d671b4430ce264b1f95e789c4",
          "message": "Merge pull request #922 from LoveDaisy/ci/rebalance-macos-e2e-slow\n\nci: rebalance macOS e2e-slow legs, add ccache, and gate Phase 2 perf to push",
          "timestamp": "2026-12-29T17:31:00+08:00",
          "tree_id": "42457e2031961d6bfd64bc908ab9907b47db77e8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e43389ba62ff0f3d671b4430ce264b1f95e789c4"
        },
        "date": 1798536974893,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1769354,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1362933.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1043906,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 1208706.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "a06f7ca2c8284b0a312f7073b17e2f155d281e71",
          "message": "Merge pull request #923 from LoveDaisy/workflow/remove-inner-and-slim-local-verification\n\nworkflow: retire test.sh inner and simplify local verification policy",
          "timestamp": "2026-12-29T17:45:03+08:00",
          "tree_id": "3aa690bee552b44c3ab0dbb97b033b8b19c68bff",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a06f7ca2c8284b0a312f7073b17e2f155d281e71"
        },
        "date": 1798537688925,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1842551.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1362499.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 868940.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 794580.9,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "70909881772e50d85294089a7ddf7e9a418684a2",
          "message": "Merge pull request #924 from LoveDaisy/goal/fix-off-by-one-continuation-drop-in-dual-layer-m\n\nFix off-by-one continuation drop in dual-layer max_hits=1 Sun",
          "timestamp": "2026-12-29T19:07:12+08:00",
          "tree_id": "497b2d757929eb1999671da24d8fad61e1e092ff",
          "url": "https://github.com/LoveDaisy/Lumice/commit/70909881772e50d85294089a7ddf7e9a418684a2"
        },
        "date": 1798542627684,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1604830.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1360384.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1018949.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 754616.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "1b6f0fb5b08339c7fa1fb191f5bf7b6bcc05cf74",
          "message": "Merge pull request #926 from LoveDaisy/goal/restore-direct-lamp-energy-for-parry-pyramid-and\n\nRestore direct Lamp energy for Parry, pyramid, and random crystals",
          "timestamp": "2026-12-29T19:45:15+08:00",
          "tree_id": "2734ea936d978122bc5530c60f35d12d141461fc",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1b6f0fb5b08339c7fa1fb191f5bf7b6bcc05cf74"
        },
        "date": 1798545453857,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 2534755.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1360324.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1100987.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 1130206,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "a52cb22f5de435e8c05e20f45563f0d9a8b17f9a",
          "message": "Merge pull request #927 from LoveDaisy/ci/register-parity-cold-metal-and-drain-timeout\n\nci: register parity cold-Metal warm-up baselines and widen drain timeout",
          "timestamp": "2026-12-29T20:03:49+08:00",
          "tree_id": "746a8a7b36f1572a849c130063844c9e8d7fde12",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a52cb22f5de435e8c05e20f45563f0d9a8b17f9a"
        },
        "date": 1798546020867,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1774393.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1347212.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1364917.5,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 746881.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "e73d439c50de015bd7d18dd535241215f29f90ab",
          "message": "Merge pull request #928 from LoveDaisy/ci/metal-session-warmup-fixture\n\nci: isolate macOS Metal warm-up in a session fixture and prune cold-start registry entries",
          "timestamp": "2026-12-29T20:56:25+08:00",
          "tree_id": "72627b8fa888bf8e1f89d3edd1aa9aed99ec7f3f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e73d439c50de015bd7d18dd535241215f29f90ab"
        },
        "date": 1798549217844,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 2064029.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1362812.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1360170.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 807566,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "db938c5ba8a6356f4ecdecda3109ef99e34558cf",
          "message": "Merge pull request #929 from LoveDaisy/ci/enforce-linear-pr-history\n\nci: enforce linear rebase-only PR history in CI and local merge hooks",
          "timestamp": "2026-12-29T21:07:30+08:00",
          "tree_id": "46e071b1f58fd2d10450311901706d7522f09441",
          "url": "https://github.com/LoveDaisy/Lumice/commit/db938c5ba8a6356f4ecdecda3109ef99e34558cf"
        },
        "date": 1798549834389,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1150975.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1472581.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 940843.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 738573.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "91fb10ee359a4e9c35947afd26f328581e92cb28",
          "message": "Merge pull request #925 from LoveDaisy/goal/add-lamp-outline-overlay-to-analyze-gui\n\nAdd Lamp Outline overlay to Analyze GUI",
          "timestamp": "2026-12-29T21:25:28+08:00",
          "tree_id": "bf0e1d495d38cb9eabea90315c8384ee79480fa3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/91fb10ee359a4e9c35947afd26f328581e92cb28"
        },
        "date": 1798550929982,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1850990.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1358521.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1025928.3,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 929869.3,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "a287ad869d49f4fd8f1529a8b78398196f1848a0",
          "message": "Merge pull request #930 from LoveDaisy/goal/cut-release-5-2-3\n\nCut release 5.2.3",
          "timestamp": "2026-12-29T21:56:20+08:00",
          "tree_id": "b48ae272993202d6bdabb366fb53853aa30d543b",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a287ad869d49f4fd8f1529a8b78398196f1848a0"
        },
        "date": 1798552762016,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1979665.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1360890.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1355124.2,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6973P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 881701.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "15060a7872a13539e7b406e527c94402b22bbc5b",
          "message": "Merge pull request #931 from LoveDaisy/ci/slim-metal-cold-start-e2e\n\nci(test): hoist Metal session warm-up and cut redundant cold-start subprocesses",
          "timestamp": "2026-12-29T23:35:29+08:00",
          "tree_id": "ac331e2ce0c257832cb3f6087d74c4982661a25d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/15060a7872a13539e7b406e527c94402b22bbc5b"
        },
        "date": 1798558695154,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1672489.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1359347.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 942956.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 1150230.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "1df569497a70845a3538fe62508be0dcec70d57c",
          "message": "Merge pull request #932 from LoveDaisy/goal/aggressively-trim-redundant-slow-e2e-cases-in-te\n\nAggressively trim redundant slow E2E cases in test_divergent_light_parity.py",
          "timestamp": "2026-12-30T00:25:47+08:00",
          "tree_id": "ef6a754c9aefb9544427f5c14fbd3aa7b0fe0e91",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1df569497a70845a3538fe62508be0dcec70d57c"
        },
        "date": 1798561726983,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1992075.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1471019.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 862443.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 1176541.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "2f55a652c4a112e2192945f1d559060b8e8475a6",
          "message": "Merge pull request #933 from LoveDaisy/goal/move-metal-throughput-tracking-to-bench-ipo-gh-p\n\nMove Metal throughput tracking to bench-ipo gh-pages and retire CI Phase 2",
          "timestamp": "2026-12-30T01:00:44+08:00",
          "tree_id": "60b7d1018c658c1b3de57882431cf87a320b5086",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2f55a652c4a112e2192945f1d559060b8e8475a6"
        },
        "date": 1798563876867,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1959406.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1360162.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 941910.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 887939.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "6f6912c78b317a462daa85aaa583a88f98382313",
          "message": "Merge pull request #934 from LoveDaisy/goal/run-globe-far-side-parity-in-process-to-avoid-co\n\nRun globe far-side parity in-process to avoid cold Metal CLI startup",
          "timestamp": "2026-12-30T01:36:11+08:00",
          "tree_id": "89c0abe71ad556fbf3083bcd9971ff7daa059ed2",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6f6912c78b317a462daa85aaa583a88f98382313"
        },
        "date": 1798565950639,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1913387.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1474091.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 942549.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 889037.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0db913308b4353ac23d09701d9061ab6807fb51a",
          "message": "Merge pull request #939 from LoveDaisy/goal/fix-gui-analyze-doc-facts-and-deduplicate-analyz\n\nFix GUI/Analyze doc facts and deduplicate Analyze prose (EN/ZH)",
          "timestamp": "2026-12-30T09:24:59+08:00",
          "tree_id": "0fc5ed63c51564f0e68fd5f2d32ec2ecd0fa36c1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0db913308b4353ac23d09701d9061ab6807fb51a"
        },
        "date": 1798594137444,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1708239.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1470672.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1102523.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 742523.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "f73123290851acc31ae1a6392204cf74114d5cad",
          "message": "Merge pull request #940 from LoveDaisy/goal/fix-factual-errors-and-drift-in-configuration-do\n\nFix factual errors and drift in configuration docs (EN/ZH)",
          "timestamp": "2026-12-30T09:36:24+08:00",
          "tree_id": "a9c4d6c6569957062a48142cc67db3c910ac5894",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f73123290851acc31ae1a6392204cf74114d5cad"
        },
        "date": 1798594746043,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 2384367.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1360492.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1005915.7,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 929854.3,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "b1a98e4cbd0a33945de74a1d6bde3a101326254a",
          "message": "Merge pull request #941 from LoveDaisy/goal/fix-factual-errors-across-landing-pages-and-user\n\nFix factual errors across landing pages and user manual (EN/ZH)",
          "timestamp": "2026-12-30T09:50:09+08:00",
          "tree_id": "24fdbbda78d0e8f23aa996c6670405fac22d0cc1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b1a98e4cbd0a33945de74a1d6bde3a101326254a"
        },
        "date": 1798595628814,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1570181,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1359504.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1332358.2,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 1204399.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0373f466f18b9f11bc64e83f40ed35c92b41da8b",
          "message": "Merge pull request #942 from LoveDaisy/goal/consolidate-presenter-test-boundary-analyze-help\n\nConsolidate presenter test boundary, Analyze helpers, and quick scope",
          "timestamp": "2026-12-30T10:04:26+08:00",
          "tree_id": "f58f8630ed6366e249b5ea6b602a4e43b5638fa3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0373f466f18b9f11bc64e83f40ed35c92b41da8b"
        },
        "date": 1798596439875,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1781068.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1362475.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1109832.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 902871.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "5823a5503335cab666daa352e9db8c4fa8624c7a",
          "message": "Merge pull request #943 from LoveDaisy/goal/fix-cli-config-error-reporting-ray-num-validatio\n\nFix CLI config error reporting, ray_num validation, and help text",
          "timestamp": "2026-12-30T10:42:32+08:00",
          "tree_id": "feddc3aa9f607a66d9e56d041442f0671b926f5c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/5823a5503335cab666daa352e9db8c4fa8624c7a"
        },
        "date": 1798598794882,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1671623.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1473324.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1106051.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 900691.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "99182b5a18188b90beb06c3e58766329a7252785",
          "message": "Merge pull request #944 from LoveDaisy/goal/add-fast-pytest-mechanical-guard-for-doc-json-bl\n\nAdd fast pytest mechanical guard for doc JSON blocks and constants",
          "timestamp": "2026-12-30T11:12:08+08:00",
          "tree_id": "fd6cd05a2e051d934111725a1e61424b433262ee",
          "url": "https://github.com/LoveDaisy/Lumice/commit/99182b5a18188b90beb06c3e58766329a7252785"
        },
        "date": 1798600577574,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1737441.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1362240.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 938875.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 809261.6,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "21911e40ddbca2947c1391308f12ca22520105fc",
          "message": "Merge pull request #945 from LoveDaisy/goal/sync-post-943-cli-doc-notes-and-guard-faq-json-b\n\nSync post-#943 CLI doc notes and guard FAQ JSON blocks",
          "timestamp": "2026-12-30T11:36:02+08:00",
          "tree_id": "bea80ebde509f171bb15fac97484547e9f0fc497",
          "url": "https://github.com/LoveDaisy/Lumice/commit/21911e40ddbca2947c1391308f12ca22520105fc"
        },
        "date": 1798601991580,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1758927.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1362133.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1356946.5,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 1151996.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "1144bbf200582a207d6c5332e8a5e687bb499692",
          "message": "Merge pull request #946 from LoveDaisy/goal/refactor-analyzeruntime-onto-unified-derivedquer\n\nRefactor AnalyzeRuntime onto unified DerivedQueryNode model",
          "timestamp": "2026-12-30T12:39:44+08:00",
          "tree_id": "31ea36774e2c1135f081ee8336441c69d8f3be22",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1144bbf200582a207d6c5332e8a5e687bb499692"
        },
        "date": 1798605783892,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1630729.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1361050.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1115749.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 699943.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "4129b3e5f03c4e1a7846e25b317ae1675034ed70",
          "message": "Merge pull request #947 from LoveDaisy/goal/expose-scene-backed-spatial-lamp-query-c-api-in\n\nExpose scene-backed spatial Lamp query C API in lumice_query.h",
          "timestamp": "2026-12-30T13:41:46+08:00",
          "tree_id": "008755b1ff32037a5dc29d5a235b76c131b131a9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/4129b3e5f03c4e1a7846e25b317ae1675034ed70"
        },
        "date": 1798609552260,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1899754.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1474189.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1535074.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 837832.4,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0937529995c6acb2704b3b9c21baba494ad726db",
          "message": "Merge pull request #948 from LoveDaisy/goal/unify-analyze-sky-raster-layout-and-capability-d\n\nUnify Analyze sky raster layout and capability-driven Inspector shell",
          "timestamp": "2026-12-30T14:59:44+08:00",
          "tree_id": "423a1b8e4d99d41379e451936d0c601c396b1f9b",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0937529995c6acb2704b3b9c21baba494ad726db"
        },
        "date": 1798614163484,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 2139826.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1361909.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1217000.8,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6973P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 750855.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "1883014152dc800ddd2fa8495157e52af2c2d4f7",
          "message": "Merge pull request #949 from LoveDaisy/goal/wire-selected-lamp-mc-sky-preview-into-analyze\n\nWire selected Lamp MC sky preview into Analyze",
          "timestamp": "2026-12-30T17:27:40+08:00",
          "tree_id": "f727b190ea992f1e8c7442d27dc956d0ef5173f6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1883014152dc800ddd2fa8495157e52af2c2d4f7"
        },
        "date": 1798623111832,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1902026.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1364716.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1045390.8,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 747641.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "af6754bd8e9501e31619b1e7963e74088b82ba66",
          "message": "Merge pull request #950 from LoveDaisy/goal/add-implot-lamp-distance-profile-and-brushing-in\n\nAdd ImPlot Lamp distance profile and brushing in Inspector",
          "timestamp": "2026-12-30T19:04:16+08:00",
          "tree_id": "7b4185e929d9370ced5d36f53d95d8ce1958d30f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/af6754bd8e9501e31619b1e7963e74088b82ba66"
        },
        "date": 1798628842385,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1760455.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1354808.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1362607.9,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 934699.4,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "96402e69fb857ee156fff9b035a8fc95e79a9c08",
          "message": "Merge pull request #951 from LoveDaisy/goal/expose-lamp-distance-extent-and-256x128-sky-grid\n\nExpose Lamp distance extent and 256x128 sky grid",
          "timestamp": "2027-01-01T00:03:17+08:00",
          "tree_id": "a279c3a90bb4ad38b24bf80b5b44fe54e17c75b4",
          "url": "https://github.com/LoveDaisy/Lumice/commit/96402e69fb857ee156fff9b035a8fc95e79a9c08"
        },
        "date": 1798733236936,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 2518808.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1352980.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1053174.3,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 786247.6,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "fd74d5e81ba921455cf26ae0512fb621ac986108",
          "message": "Merge pull request #952 from LoveDaisy/goal/align-lamp-inspector-ux-whole-sky-scope-adaptive\n\nAlign Lamp Inspector UX, Whole-Sky scope, adaptive bins, and smooth 256x128 preview",
          "timestamp": "2027-01-01T01:47:42+08:00",
          "tree_id": "bb6fd8aca8402fc1eda3f2dfe67b084b098bf0b3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/fd74d5e81ba921455cf26ae0512fb621ac986108"
        },
        "date": 1798739470829,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1635796.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1473936.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1533237,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 1117562.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "87af459bcf243e132701d79593ef53a9d87adcb3",
          "message": "Merge pull request #953 from LoveDaisy/goal/keep-lamp-distance-profiles-independent-of-range\n\nKeep Lamp distance profiles independent of range filters",
          "timestamp": "2027-01-01T03:30:19+08:00",
          "tree_id": "b231cadeb51efda65006a32610f1389f5133a3da",
          "url": "https://github.com/LoveDaisy/Lumice/commit/87af459bcf243e132701d79593ef53a9d87adcb3"
        },
        "date": 1798745650204,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1938489.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1476813.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 949265.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 748612.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "a02fd98b36e47ebd64e2a08d94f64c0d27afaa4c",
          "message": "Merge pull request #958 from LoveDaisy/goal/stabilize-lamp-path-selection-and-clarify-outlin\n\nStabilize Lamp path selection and clarify outline legends",
          "timestamp": "2027-01-01T06:59:50+08:00",
          "tree_id": "73b9105d085d331dd6546ee4d75f38e41959b1cb",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a02fd98b36e47ebd64e2a08d94f64c0d27afaa4c"
        },
        "date": 1798758151431,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 2515444.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1364028.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1018959.4,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 881534.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "6bae9a1732430b88fb5439a40aae33512de0fcf3",
          "message": "Merge pull request #959 from LoveDaisy/goal/extend-street-lamp-distance-controls-to-kilometr\n\nExtend street lamp distance controls to kilometre scales",
          "timestamp": "2027-01-01T07:33:43+08:00",
          "tree_id": "4d8b7dbd7baa148070a09de53dc431b6da67fd2f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6bae9a1732430b88fb5439a40aae33512de0fcf3"
        },
        "date": 1798760215489,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1721501,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1362598.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1115371.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 1169058.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "27f32b19014497a68db03d74aefd45fc613e23e7",
          "message": "Merge pull request #960 from LoveDaisy/goal/keep-lamp-inspector-open-across-repeated-analysi\n\nKeep Lamp Inspector open across repeated analysis runs",
          "timestamp": "2027-01-01T08:20:30+08:00",
          "tree_id": "1e0674adf83f2ad1d969efcb6b221f5ae75947b8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/27f32b19014497a68db03d74aefd45fc613e23e7"
        },
        "date": 1798763002602,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1930628.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1474890.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1367558.1,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 932613.1,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6973P-C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "3695c7bcc2b2d080f895c4f60ccd7dbb80632512",
          "message": "Merge pull request #961 from LoveDaisy/goal/document-gui-automation-input-troubleshooting\n\nDocument GUI automation input troubleshooting",
          "timestamp": "2027-01-01T09:17:19+08:00",
          "tree_id": "5ff2150ceba55b9d0419e53449ed0b1c0e6a8f44",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3695c7bcc2b2d080f895c4f60ccd7dbb80632512"
        },
        "date": 1798766393303,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1683021.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1362959.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1059615.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 900177.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "00dd2eeb6d3e21392b07644816e18a90d253a6da",
          "message": "Merge pull request #962 from LoveDaisy/goal/prevent-gui-startup-from-clobbering-user-logs\n\nPrevent GUI startup from clobbering user logs",
          "timestamp": "2027-01-01T10:09:52+08:00",
          "tree_id": "8215446370a0ba2b99fb94cd50612869478c113d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/00dd2eeb6d3e21392b07644816e18a90d253a6da"
        },
        "date": 1798769576670,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1860439.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1363453.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 947161.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 894639.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "378bf5734431c918df54533f43edf9e2186c8fc6",
          "message": "Merge pull request #963 from LoveDaisy/goal/enable-direct-distance-sweeping-with-comparable\n\nEnable direct distance sweeping with comparable Lamp heatmaps",
          "timestamp": "2027-01-01T10:31:08+08:00",
          "tree_id": "c9a207e15ed15d6cb22ecea6fe121a4d4d323ef9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/378bf5734431c918df54533f43edf9e2186c8fc6"
        },
        "date": 1798770848674,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1947257.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1361886.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1397111.5,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6973P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 743667.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "51b488a7c870a402a2a116f7b2cce88f42312d2b",
          "message": "Merge pull request #964 from LoveDaisy/goal/bound-lamp-path-analysis-and-correct-random-orie\n\nBound Lamp path analysis and correct Random orientation handling",
          "timestamp": "2027-01-01T14:43:57+08:00",
          "tree_id": "f9f342576620d9aced16da13a52fe7b8e857e847",
          "url": "https://github.com/LoveDaisy/Lumice/commit/51b488a7c870a402a2a116f7b2cce88f42312d2b"
        },
        "date": 1798786082750,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1553817.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1470387.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1518545.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 897674.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "eee4bce77dd6f34758e7bc6b5176999ce933e793",
          "message": "Merge pull request #965 from LoveDaisy/goal/preserve-lamp-inspection-and-uninterrupted-roi-g\n\nPreserve Lamp inspection and ROI gesture ownership across changes",
          "timestamp": "2027-01-01T15:27:29+08:00",
          "tree_id": "ccc04a04ba809f70a8e0d1ccdba54da1789bb8a5",
          "url": "https://github.com/LoveDaisy/Lumice/commit/eee4bce77dd6f34758e7bc6b5176999ce933e793"
        },
        "date": 1798788633559,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1817696.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1362592.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1007730.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 938503.2,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6973P-C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "204afe6360efcfbef60ae8676918d0dbd145d893",
          "message": "Merge pull request #966 from LoveDaisy/goal/distinguish-lamp-distance-selections-and-simplif\n\nClarify Lamp distance selections and simplify uncertainty display",
          "timestamp": "2027-01-01T16:01:50+08:00",
          "tree_id": "22c11e0c70933c5d1df320062f9cdff70cee352a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/204afe6360efcfbef60ae8676918d0dbd145d893"
        },
        "date": 1798790689530,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 2178226,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1365048.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1141778,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 744991.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0d159632814bb33ffc052703a795da05884015e8",
          "message": "Merge pull request #968 from LoveDaisy/goal/clarify-kilometre-scale-lamp-geometry-and-beam-i\n\nClarify kilometre-scale lamp geometry and beam illustrations",
          "timestamp": "2027-01-01T16:58:55+08:00",
          "tree_id": "be2a064b0cf2e6fcb829edd22f53de13f19c2052",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0d159632814bb33ffc052703a795da05884015e8"
        },
        "date": 1798794230316,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1646914.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1363011.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 947484.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 822585,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "20f0fbff551a67b7dce4ee6721234ded7bca0928",
          "message": "Merge pull request #967 from LoveDaisy/goal/keep-lamp-sky-visible-and-clarify-analysis-statu\n\nKeep Lamp sky visible and clarify analysis status",
          "timestamp": "2027-01-01T17:52:44+08:00",
          "tree_id": "ff3b7c2f0ce704cc1a1aa360d604c894c03ad32c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/20f0fbff551a67b7dce4ee6721234ded7bca0928"
        },
        "date": 1798797349411,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1852013,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1475864.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1365666.9,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 1205331.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "d54e894e5476ffac6de21868eb195ebeab6695df",
          "message": "Merge pull request #969 from LoveDaisy/goal/add-render-rays-clean-examples-and-bundle-into-r\n\nAdd render --rays, clean examples, and bundle into releases",
          "timestamp": "2027-01-02T03:09:10+08:00",
          "tree_id": "f10b055eae11a3ac01d35296810268ec4052a913",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d54e894e5476ffac6de21868eb195ebeab6695df"
        },
        "date": 1798830740934,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 2018211.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1366625.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1454375.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 784253.6,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "8eea5918fe9ffec6e3fb0425536021b01eced6a5",
          "message": "Merge pull request #970 from LoveDaisy/goal/overhaul-user-manual-prebuilt-path-concepts-and\n\nOverhaul user manual: prebuilt path, concepts, and Recipe 3",
          "timestamp": "2027-01-02T03:40:57+08:00",
          "tree_id": "27d037fe1f93995d81736858ac2e87a45539a9da",
          "url": "https://github.com/LoveDaisy/Lumice/commit/8eea5918fe9ffec6e3fb0425536021b01eced6a5"
        },
        "date": 1798832649734,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 2059852.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1366263.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1422632.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 828542,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "b379cf54e138b7ee1cae38a5aa08a01ddb3102a0",
          "message": "Merge pull request #971 from LoveDaisy/goal/add-3d-spatial-density-and-box-brushing-to-lamp\n\nAdd 3D spatial density and box brushing to Lamp Inspector",
          "timestamp": "2027-01-02T03:55:34+08:00",
          "tree_id": "8094f87c5780a7bcdc0f7673d9202386d8b005b1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b379cf54e138b7ee1cae38a5aa08a01ddb3102a0"
        },
        "date": 1798833514300,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 2451727.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1357570.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 946370.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 810226,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "42fd55bf8781e13ceb84277a9ab55aa006fc5e47",
          "message": "Merge pull request #972 from LoveDaisy/goal/add-lamp-sample-picking-and-3d-crystal-inspectio\n\nAdd Lamp sample picking and 3D crystal inspection",
          "timestamp": "2027-01-02T05:05:17+08:00",
          "tree_id": "7d81146c2b783a48e76dd6bc273978cd4c92536e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/42fd55bf8781e13ceb84277a9ab55aa006fc5e47"
        },
        "date": 1798837789958,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1806583.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1359850.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 862240.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 886553.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "44610de65f5f019bb62dd4899e39a3a5e39ac272",
          "message": "Merge pull request #973 from LoveDaisy/goal/fix-lamp-eye-view-projection-sign-and-bare-imgui\n\nFix Lamp Eye-view projection sign and bare-ImGui binary diff crash",
          "timestamp": "2027-01-02T06:08:16+08:00",
          "tree_id": "64dc1f75659aa80e06cf1a0aa82e5d3be8888e0a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/44610de65f5f019bb62dd4899e39a3a5e39ac272"
        },
        "date": 1798841534338,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 2001985.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1477204.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1022711.5,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 720750.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "1544b4a4d04859a56949e1a84cb2b94a999cf682",
          "message": "Merge pull request #974 from LoveDaisy/goal/rewrite-analyze-manual-ch-06-and-regenerate-all\n\ndocs: rewrite Analyze manual ch.06 and regenerate v5.3.0 figures",
          "timestamp": "2027-01-02T08:37:07+08:00",
          "tree_id": "17cf11ab37103d11602c74b40ecac22d55576fed",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1544b4a4d04859a56949e1a84cb2b94a999cf682"
        },
        "date": 1798850428527,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1504183.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1368234.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 949219,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 953718.5,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "9f39ce10612bc82d484b99ca8ad427eaa5e177d7",
          "message": "Merge pull request #975 from LoveDaisy/goal/polish-lamp-inspector-layout-sample-pane-and-out\n\nPolish Lamp Inspector layout, sample pane, and outline clarity",
          "timestamp": "2027-01-02T10:02:40+08:00",
          "tree_id": "25aac72e1961fbf66b52349585551112d2e9a198",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9f39ce10612bc82d484b99ca8ad427eaa5e177d7"
        },
        "date": 1798855570345,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 2173533.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1369670.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1107250.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 737504.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "54ab2a073bd505191dd3637cb909ae823b21e37a",
          "message": "Merge pull request #976 from LoveDaisy/goal/fix-3d-density-orbit-drag-direction-and-unify-in\n\nFix 3D Density orbit drag direction and unify Inspector default size",
          "timestamp": "2027-01-02T11:44:13+08:00",
          "tree_id": "51676017687ebc9b42f66d211abd1b9f23757327",
          "url": "https://github.com/LoveDaisy/Lumice/commit/54ab2a073bd505191dd3637cb909ae823b21e37a"
        },
        "date": 1798861641980,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1644409.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1364252,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1356125.1,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 878760.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "8211e487c24a47ecbdf22de0e71905fb9fe33a0f",
          "message": "Merge pull request #977 from LoveDaisy/goal/refresh-five-lamp-analyze-documentation-figures\n\ndocs: refresh five Lamp Analyze figures for polished UI",
          "timestamp": "2027-01-02T12:14:49+08:00",
          "tree_id": "23e3ff2a7f94b354dfba5922843f6e08d858382a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/8211e487c24a47ecbdf22de0e71905fb9fe33a0f"
        },
        "date": 1798863484717,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1466752.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1363322.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1101435.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 858437,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "75882e67c90ae9ac852d6ef162abf0600850cf05",
          "message": "Merge pull request #978 from LoveDaisy/goal/cut-release-5-3-0\n\nCut release 5.3.0",
          "timestamp": "2027-01-02T12:33:35+08:00",
          "tree_id": "371607d11950196a1e271804b67aeadc4a367eec",
          "url": "https://github.com/LoveDaisy/Lumice/commit/75882e67c90ae9ac852d6ef162abf0600850cf05"
        },
        "date": 1798864668862,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1807073.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1474268.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 938781.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 735536.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "15fd6762b658d91207b2048c8b8756449eb6bb99",
          "message": "Merge pull request #979 from LoveDaisy/goal/allow-bundled-examples-and-quickstart-in-windows\n\nAllow bundled examples and QUICKSTART in Windows package check",
          "timestamp": "2027-01-02T13:14:58+08:00",
          "tree_id": "87996bc60843209ca5b140a18fb2e6f5a77375ae",
          "url": "https://github.com/LoveDaisy/Lumice/commit/15fd6762b658d91207b2048c8b8756449eb6bb99"
        },
        "date": 1798867067017,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1770092.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1368524.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1046155.4,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 800988.9,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "97956004f12baaf26f60a798ea638246989a551e",
          "message": "Merge pull request #981 from LoveDaisy/goal/prune-obsolete-scripts-unasserted-gui-captures-a\n\nPrune obsolete scripts, unasserted GUI captures, and add anti-bloat rules",
          "timestamp": "2027-01-02T17:30:54+08:00",
          "tree_id": "cdc587a9a55ba30551b9a97d5bc2732736060c62",
          "url": "https://github.com/LoveDaisy/Lumice/commit/97956004f12baaf26f60a798ea638246989a551e"
        },
        "date": 1798882426688,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1964006.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1474397,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1413777.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 888229.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "3bf12bcf482c12f19a598478720fc36af6caceb8",
          "message": "Merge pull request #980 from LoveDaisy/goal/remove-dead-core-code-and-share-filter-shared-h\n\nRemove dead core code and share filter_shared.h in MSL",
          "timestamp": "2027-01-02T17:57:43+08:00",
          "tree_id": "cd8bd10567b5380b2abf091ab8ba546e216b9806",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3bf12bcf482c12f19a598478720fc36af6caceb8"
        },
        "date": 1798884462334,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1703126.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1364842.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1356555.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 793829.4,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "e83a3486186f30d13c0cd083d437654c3d869b25",
          "message": "Merge pull request #982 from LoveDaisy/goal/consolidate-lumice-scene-c-abi-onto-canonical-co\n\nConsolidate LUMICE_Scene C ABI onto canonical Core JSON",
          "timestamp": "2027-01-02T18:33:17+08:00",
          "tree_id": "df8e8f8b34d04d938a5de2c11c2e86121947f697",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e83a3486186f30d13c0cd083d437654c3d869b25"
        },
        "date": 1798886224862,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 2072519.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1475429.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 942638.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 1246301,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor                \\nCores: 4"
          }
        ]
      }
    ],
    "Parallel Efficiency": [
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "c783632e3c417579e93967446f9dfa988f7ff0ed",
          "message": "Merge pull request #873 from LoveDaisy/goal/use-discrete-gpu-and-rgba16f-for-high-res-previe\n\nUse discrete GPU and RGBA16F for high-res preview",
          "timestamp": "2026-12-24T11:34:33+08:00",
          "tree_id": "4fbd250a12c499635fdfbbd2a5d06cd6eb349344",
          "url": "https://github.com/LoveDaisy/Lumice/commit/c783632e3c417579e93967446f9dfa988f7ff0ed"
        },
        "date": 1798083457650,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 96.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.6,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 95.2,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "35475ecc74400a6251c1c80d9417880277723676",
          "message": "Merge pull request #874 from LoveDaisy/goal/share-gpu-orientation-and-root-parameter-packing\n\nShare GPU orientation and root parameter packing across CUDA and Metal",
          "timestamp": "2026-12-24T12:34:44+08:00",
          "tree_id": "72c68f18905b5d4de044b630e68b684c0d9d00f8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/35475ecc74400a6251c1c80d9417880277723676"
        },
        "date": 1798087060716,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 101.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.2,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.8,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "bb85a8d8d50ccbeb660a3a5161f5ca5a72a2ca16",
          "message": "Merge pull request #875 from LoveDaisy/goal/unify-projected-triangle-entry-for-generated-and\n\nUnify projected triangle entry for generated and continued GPU rays",
          "timestamp": "2026-12-24T14:17:44+08:00",
          "tree_id": "60742324698721a0e2428026aa8d41e8eb6cce1c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/bb85a8d8d50ccbeb660a3a5161f5ca5a72a2ca16"
        },
        "date": 1798093268535,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 86.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.2,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.8,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "b5031e07779fdf0d4c9eb337743a0d75fcf96050",
          "message": "Merge pull request #876 from LoveDaisy/goal/separate-finite-distance-sampling-eligibility-fr\n\nSeparate finite-distance sampling eligibility from GPU parameter packing",
          "timestamp": "2026-12-24T17:35:52+08:00",
          "tree_id": "b6680cbd0327eb2a64e9e8dcc2ae8d09803d03b0",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b5031e07779fdf0d4c9eb337743a0d75fcf96050"
        },
        "date": 1798105134431,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 91,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.4,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.6,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "08d9d7d27dd8ff41093ed41611ef1b20befb0792",
          "message": "Merge pull request #877 from LoveDaisy/goal/share-gpu-renderer-plane-layout-across-session-s\n\nShare GPU renderer plane layout across session setup and readback",
          "timestamp": "2026-12-24T18:46:47+08:00",
          "tree_id": "72fd78ef891a6ec5058a5b49a0db7aaf14720e2c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/08d9d7d27dd8ff41093ed41611ef1b20befb0792"
        },
        "date": 1798109448310,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 91.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.8,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "3d3e19c1ae09d26917b68ffea276e0a8b89309ec",
          "message": "Merge pull request #878 from LoveDaisy/goal/isolate-metal-session-preparation-from-retained\n\nIsolate Metal session preparation from retained accumulation and resource lifetime",
          "timestamp": "2026-12-24T20:27:53+08:00",
          "tree_id": "e09dff72931a145c1585621ab45d6295c276a09c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3d3e19c1ae09d26917b68ffea276e0a8b89309ec"
        },
        "date": 1798115470124,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 84.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.7,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 90.6,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "880fee53c8393639ff2f0f8165ab730bd293dbc8",
          "message": "Merge pull request #879 from LoveDaisy/goal/separate-cuda-session-setup-retained-buffers-and\n\nSeparate CUDA session setup, retained buffers and teardown responsibilities",
          "timestamp": "2026-12-24T22:12:23+08:00",
          "tree_id": "2390f6ac2ffd685859cbb3ad863433794c13512f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/880fee53c8393639ff2f0f8165ab730bd293dbc8"
        },
        "date": 1798121751752,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 87.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.1,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.3,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "e3357b5717c087cb8ecb528d71640a47ab03aa11",
          "message": "Merge pull request #880 from LoveDaisy/goal/unify-metal-crystal-dispatch-completion-across-g\n\nUnify Metal crystal dispatch completion across generated and continuation roots",
          "timestamp": "2026-12-24T23:34:18+08:00",
          "tree_id": "6a0d780105bdfaafa5fc5a901c80af09df36c4d5",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e3357b5717c087cb8ecb528d71640a47ab03aa11"
        },
        "date": 1798126644472,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 83.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.2,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 96.8,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "759cfb21642f202fdef7016230a22a4d65b92226",
          "message": "Merge pull request #881 from LoveDaisy/goal/separate-cuda-layer-execution-from-root-preparat\n\nSeparate CUDA layer execution from root preparation and completion accounting",
          "timestamp": "2026-12-25T00:49:36+08:00",
          "tree_id": "de35fd8f426ffd486191a7d08d4f66e6ab0d310e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/759cfb21642f202fdef7016230a22a4d65b92226"
        },
        "date": 1798131222208,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 90.7,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.4,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 90,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "c82830cf0ef0f3c364c1ca4073278d6132521c3d",
          "message": "Merge pull request #883 from LoveDaisy/goal/promote-mc-verification-primitives-and-numerical\n\nPromote MC verification primitives and numerical boundary docs",
          "timestamp": "2026-12-25T11:44:07+08:00",
          "tree_id": "4dde8216eba0686e9ebe0ba96273cb98537b0e9e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/c82830cf0ef0f3c364c1ca4073278d6132521c3d"
        },
        "date": 1798170545155,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 79.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.5,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.4,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "9dd41871743158297f811d53e04612a7c1323ded",
          "message": "Merge pull request #884 from LoveDaisy/goal/smooth-nthelementp99-quantile-to-eliminate-spars\n\nSmooth NthElementP99 quantile to eliminate sparse-scene rank jump",
          "timestamp": "2026-12-25T12:08:08+08:00",
          "tree_id": "7d6bc9968af6d2376bfb4bb70adaec08a1c06bfe",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9dd41871743158297f811d53e04612a7c1323ded"
        },
        "date": 1798171868164,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 90.5,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.2,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "bc3efd0958f0d9e0e6b3cc8bfc9c164683e6f0e3",
          "message": "Merge pull request #882 from LoveDaisy/goal/randomize-default-gpu-seed-across-fresh-processe\n\nRandomize default GPU seed across fresh processes",
          "timestamp": "2026-12-25T13:03:24+08:00",
          "tree_id": "dd0a456b1bd7d7c31fb589bb3714d4adb29157fb",
          "url": "https://github.com/LoveDaisy/Lumice/commit/bc3efd0958f0d9e0e6b3cc8bfc9c164683e6f0e3"
        },
        "date": 1798175182229,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 92.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.4,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.1,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "108b98b8aafdc18327b91027f3b3bb1748ff537f",
          "message": "Merge pull request #885 from LoveDaisy/goal/generalize-and-ship-full-face-sun-entry-across-c\n\nGeneralize and ship Full-Face Sun Entry across CPU, Metal, and CUDA",
          "timestamp": "2026-12-25T23:04:22+08:00",
          "tree_id": "271a8020b0778202156ca34b155d9ce4a70258ac",
          "url": "https://github.com/LoveDaisy/Lumice/commit/108b98b8aafdc18327b91027f3b3bb1748ff537f"
        },
        "date": 1798211241883,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 88.5,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.9,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.8,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "a8ff6be4db3e602bd19a808d951ad020d82d5e7f",
          "message": "Merge pull request #886 from LoveDaisy/goal/cut-release-5-2-2\n\nCut release 5.2.2",
          "timestamp": "2026-12-25T23:48:15+08:00",
          "tree_id": "016171332c3c8909c710dd5730c3ec558dafbe6d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a8ff6be4db3e602bd19a808d951ad020d82d5e7f"
        },
        "date": 1798214009041,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 88.7,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.4,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "abc7c910e604a76cbe937fd9839c30b9af48f010",
          "message": "Merge pull request #887 from LoveDaisy/goal/unify-literal-raypath-capacity-to-64-hits\n\nUnify literal raypath capacity to 64 hits",
          "timestamp": "2026-12-26T03:39:54+08:00",
          "tree_id": "bbf7d80bf575138ee63866ae29db42dbd3049743",
          "url": "https://github.com/LoveDaisy/Lumice/commit/abc7c910e604a76cbe937fd9839c30b9af48f010"
        },
        "date": 1798227836645,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 81.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.2,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.2,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "d7d1ff27cecf519a61f60b1605b894a3c084a7c7",
          "message": "Merge pull request #888 from LoveDaisy/goal/eliminate-cpu-long-path-storage-overflow\n\nEliminate CPU long-path storage overflow",
          "timestamp": "2026-12-26T12:13:02+08:00",
          "tree_id": "2e46ccfc69037c89ce73417cf649d1f834e80f43",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d7d1ff27cecf519a61f60b1605b894a3c084a7c7"
        },
        "date": 1798258656482,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 113.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.7,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 92.1,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "316d88ecdb440ca4137b456047d1d5fd4ff4afe8",
          "message": "Merge pull request #889 from LoveDaisy/goal/accelerate-apple-silicon-sun-tracing-while-prese\n\nAccelerate Apple Silicon Sun tracing while preserving event order",
          "timestamp": "2026-12-26T15:04:38+08:00",
          "tree_id": "f40fb6cec9c566d5689403d5c757446ee45d9fd9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/316d88ecdb440ca4137b456047d1d5fd4ff4afe8"
        },
        "date": 1798268853216,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 82.5,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.3,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 97.8,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "a9df25d9e0a0c49a0a17975fd17d07186db7a6fe",
          "message": "Merge pull request #890 from LoveDaisy/goal/validate-adaptive-sun-replay-and-recover-batch-t\n\nValidate adaptive Sun replay and recover batch throughput",
          "timestamp": "2026-12-26T17:01:26+08:00",
          "tree_id": "adcc7b96880c7c03941e209088d489c635e9632d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a9df25d9e0a0c49a0a17975fd17d07186db7a6fe"
        },
        "date": 1798275864532,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 89.7,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 92.9,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "ca9c818c7d5889a39363ec9e0a58f9e14ca3c001",
          "message": "Merge pull request #891 from LoveDaisy/goal/dbfea9adf3853ad2\n\nAudit current ImGui usage and deliver the first improvement in Analyze overlay commands. Trace recurring friction across",
          "timestamp": "2026-12-27T03:00:35+08:00",
          "tree_id": "9539517b27dcac86c8bf7f0579ebf18d7bbac19a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/ca9c818c7d5889a39363ec9e0a58f9e14ca3c001"
        },
        "date": 1798312007638,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 70.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.5,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 95.7,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "ed31aeee5135504585ee654874d3f972245f73c2",
          "message": "Merge pull request #893 from LoveDaisy/goal/fix-cuda-lamp-placement-addressing\n\nFix CUDA Lamp placement addressing",
          "timestamp": "2026-12-27T04:29:15+08:00",
          "tree_id": "5b2591a4425a682caecf17efa8a65ac51c990898",
          "url": "https://github.com/LoveDaisy/Lumice/commit/ed31aeee5135504585ee654874d3f972245f73c2"
        },
        "date": 1798317269948,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 88.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.5,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 95.3,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "c892dca25dad6d8cb2704478b5f1574951bbd211",
          "message": "Merge pull request #894 from LoveDaisy/goal/keep-snapshot-pixels-valid-only-for-their-epoch\n\nfix(server): bind snapshot validity to its frozen epoch",
          "timestamp": "2026-12-27T05:42:46+08:00",
          "tree_id": "91e170546181708978801a7d05af138b781fb154",
          "url": "https://github.com/LoveDaisy/Lumice/commit/c892dca25dad6d8cb2704478b5f1574951bbd211"
        },
        "date": 1798321564004,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 79.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.4,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.9,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "3bbb4b6a56168cde3b644e2844cf1a1435fdeb67",
          "message": "Merge pull request #895 from LoveDaisy/goal/preserve-digits-in-lamp-coordinate-edits\n\nfix(gui): preserve digits in Lamp coordinate edits",
          "timestamp": "2026-12-27T07:10:25+08:00",
          "tree_id": "af7c839a2661e3f1f8cccfe4677ab22d2a8b122d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3bbb4b6a56168cde3b644e2844cf1a1435fdeb67"
        },
        "date": 1798326826986,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 87.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.3,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.7,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "4490c562b369e9479120e144fca3c3ce52e95975",
          "message": "Merge pull request #897 from LoveDaisy/goal/restore-filtered-lamp-energy-across-hit-limits\n\nRestore filtered Lamp energy across hit limits",
          "timestamp": "2026-12-27T08:46:09+08:00",
          "tree_id": "28a0c559dac1f08c258edf84acebe12a7a78ead8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/4490c562b369e9479120e144fca3c3ce52e95975"
        },
        "date": 1798332613214,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 87.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.7,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 95,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0efe0e491db9d95c719c359242093f3752fcd89b",
          "message": "Merge pull request #896 from LoveDaisy/goal/unify-registered-view-scalar-editing\n\nUnify registered View scalar editing",
          "timestamp": "2026-12-27T09:05:33+08:00",
          "tree_id": "139950491e434c1fbc04cf249282727291481a00",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0efe0e491db9d95c719c359242093f3752fcd89b"
        },
        "date": 1798333697806,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 54.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.2,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "7b20251f2676e87c5e3ab79a717a4c8b924a52a9",
          "message": "Merge pull request #899 from LoveDaisy/goal/make-metal-throughput-checks-robust-to-cpu-gains\n\nMake Metal throughput checks robust to CPU gains",
          "timestamp": "2026-12-27T10:49:05+08:00",
          "tree_id": "09373f1e03346d1045cd875efdafca56454d482e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/7b20251f2676e87c5e3ab79a717a4c8b924a52a9"
        },
        "date": 1798340091808,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 85.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.4,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "f860e5ec18588385f211a288a25ee51c79ce9a64",
          "message": "Merge pull request #898 from LoveDaisy/goal/enable-frozen-lamp-path-discovery\n\nEnable frozen Lamp path discovery",
          "timestamp": "2026-12-27T11:18:16+08:00",
          "tree_id": "9cc06585511370c1444eb0abed19b362745c67a5",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f860e5ec18588385f211a288a25ee51c79ce9a64"
        },
        "date": 1798341935211,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 83.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.6,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.4,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "2e57c780d6aa9228947ae2f6d316363305120a68",
          "message": "Merge pull request #900 from LoveDaisy/goal/explain-unlimited-lamp-reach-in-both-editors\n\nExplain unlimited Lamp reach in both editors",
          "timestamp": "2026-12-27T11:36:26+08:00",
          "tree_id": "a708e1b0ef95b1a2df59ade465c4b06de1c1d8ef",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2e57c780d6aa9228947ae2f6d316363305120a68"
        },
        "date": 1798342759434,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 67.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.6,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.7,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "7c2c99c39f9255d2abb8e9f805ef61322e528eaf",
          "message": "Merge pull request #901 from LoveDaisy/goal/isolate-concurrent-lamp-roundtrip-fixtures\n\nIsolate concurrent Lamp roundtrip fixtures",
          "timestamp": "2026-12-27T12:23:41+08:00",
          "tree_id": "d807f93d936fc5a4c841b0b76093fe5eebc1de49",
          "url": "https://github.com/LoveDaisy/Lumice/commit/7c2c99c39f9255d2abb8e9f805ef61322e528eaf"
        },
        "date": 1798345600336,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 80.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.9,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 95.9,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "6d505a6bf93c0c113dadd6c374b2673f692fa761",
          "message": "Merge pull request #902 from LoveDaisy/goal/keep-analyze-busy-until-final-results-settle\n\nKeep Analyze busy until final results settle",
          "timestamp": "2026-12-27T13:24:17+08:00",
          "tree_id": "9005145ea812d7ee02c0e0c2bc8e054bf30f46b6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6d505a6bf93c0c113dadd6c374b2673f692fa761"
        },
        "date": 1798349218752,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 87.5,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 92.2,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "7d20620f8782a03579714afe6a343e2b4b0f6b70",
          "message": "Merge pull request #903 from LoveDaisy/goal/verify-selected-lamp-contributions-and-distance\n\nVerify selected Lamp contributions and distance conservation",
          "timestamp": "2026-12-27T13:59:28+08:00",
          "tree_id": "24fb98d34b6ae9504ba8c9ba50f4aa25d096c523",
          "url": "https://github.com/LoveDaisy/Lumice/commit/7d20620f8782a03579714afe6a343e2b4b0f6b70"
        },
        "date": 1798351367196,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 85.5,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.4,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.1,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "c9c18d3cb786db4a6c5e7ce4220e13a522367ab1",
          "message": "Merge pull request #904 from LoveDaisy/goal/measure-presented-preview-frames-and-accelerate\n\nMeasure presented preview frames and accelerate XYZ uploads",
          "timestamp": "2026-12-27T15:48:57+08:00",
          "tree_id": "5bcb9eec0ccb3dd6cc9a95b9f6466d8c831d6bac",
          "url": "https://github.com/LoveDaisy/Lumice/commit/c9c18d3cb786db4a6c5e7ce4220e13a522367ab1"
        },
        "date": 1798357914850,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 63.7,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.2,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.4,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "00086e017706d3ee75d47bfaebdc822d18b07d0c",
          "message": "Merge pull request #905 from LoveDaisy/goal/trace-sun-entry-and-exit-grazing-limits\n\nTrace Sun entry and exit grazing limits",
          "timestamp": "2026-12-27T16:41:38+08:00",
          "tree_id": "096ac0d5b730e5b2209884bab39825480aa88267",
          "url": "https://github.com/LoveDaisy/Lumice/commit/00086e017706d3ee75d47bfaebdc822d18b07d0c"
        },
        "date": 1798361290981,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 93.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.9,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.2,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "2188006602aef7ab30802b50050c01eef7a9bcb9",
          "message": "Merge pull request #906 from LoveDaisy/goal/exclude-previously-displayed-sources-from-steady\n\nExclude previously displayed sources from steady preview throughput",
          "timestamp": "2026-12-27T17:02:18+08:00",
          "tree_id": "7449458fceb71cda758cc5994f6b9e1cd382175f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2188006602aef7ab30802b50050c01eef7a9bcb9"
        },
        "date": 1798362328593,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 101.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.7,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "61d6f2faf71d6e63a0e7bc530f2a88f0c0d8f5a2",
          "message": "Merge pull request #907 from LoveDaisy/goal/prevent-repeated-sun-grazing-probes-and-inflated\n\nPrevent repeated Sun grazing probes and inflated coverage counts",
          "timestamp": "2026-12-27T18:08:19+08:00",
          "tree_id": "c9c85bc3b450ae4c42b4828143848d34bd64a0d3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/61d6f2faf71d6e63a0e7bc530f2a88f0c0d8f5a2"
        },
        "date": 1798366308304,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 75.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.8,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 86.3,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "3401efb69932a0e08e0ad26e5136b04d0d1dcf0c",
          "message": "Merge pull request #908 from LoveDaisy/goal/capture-selected-lamp-contributions-from-real-cp\n\nCapture selected Lamp contributions from real CPU tracing",
          "timestamp": "2026-12-27T18:51:12+08:00",
          "tree_id": "a59d5a63272425401add1d24ed633631dc4925b8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3401efb69932a0e08e0ad26e5136b04d0d1dcf0c"
        },
        "date": 1798368858569,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 81,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.4,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.6,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "833c17bdf455aef6e618a3304719098d7253bec2",
          "message": "Merge pull request #909 from LoveDaisy/goal/improve-first-picture-and-live-drag-presentation\n\nImprove first picture and live drag presentation",
          "timestamp": "2026-12-27T19:06:33+08:00",
          "tree_id": "6ac118c5aeb1b283001e5d1393e7f25084653c24",
          "url": "https://github.com/LoveDaisy/Lumice/commit/833c17bdf455aef6e618a3304719098d7253bec2"
        },
        "date": 1798370050876,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 76.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 92.1,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "bbefd7f0c5ab6f83f96e01c45a769c97b8fb1457",
          "message": "Merge pull request #910 from LoveDaisy/goal/recover-actual-selected-lamp-ray-geometry-for-in\n\nRecover actual selected Lamp ray geometry for inspection",
          "timestamp": "2026-12-27T20:12:51+08:00",
          "tree_id": "e24aab0a51773acf15c6961f6df1fc71ec7e79e1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/bbefd7f0c5ab6f83f96e01c45a769c97b8fb1457"
        },
        "date": 1798373803202,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 79.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.9,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 95,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "dc18dc1e8176d0ffbc59d1d5102beb88d08fb23d",
          "message": "Merge pull request #911 from LoveDaisy/goal/reject-mismatched-selected-lamp-batches-before-t\n\nReject mismatched selected Lamp batches before tracing",
          "timestamp": "2026-12-27T20:29:13+08:00",
          "tree_id": "60a95ebe9413e61b1719653ba969d1a2fdf337f6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/dc18dc1e8176d0ffbc59d1d5102beb88d08fb23d"
        },
        "date": 1798375022945,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 67.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.7,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 95,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "d0c1168801db64ad3cbf7836751fac98be60ae23",
          "message": "Merge pull request #916 from LoveDaisy/goal/show-read-only-sun-grazing-overlays\n\nShow read-only Sun grazing overlays",
          "timestamp": "2026-12-27T21:03:04+08:00",
          "tree_id": "9a03fadac9f031846dffc3f09f0e802b20ccf56e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d0c1168801db64ad3cbf7836751fac98be60ae23"
        },
        "date": 1798377128581,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 91.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.6,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.2,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "08f9576ceaa5c9ebb96d737266228995bc7b6f7b",
          "message": "Merge pull request #912 from LoveDaisy/goal/compute-linked-lamp-sky-and-observer-distance-st\n\nCompute linked Lamp sky and observer distance statistics",
          "timestamp": "2026-12-27T21:40:24+08:00",
          "tree_id": "3eb8160aa7576e0827923b06a2b5cc9d2b1b79ec",
          "url": "https://github.com/LoveDaisy/Lumice/commit/08f9576ceaa5c9ebb96d737266228995bc7b6f7b"
        },
        "date": 1798379082955,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 81.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.8,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.4,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "ef2468ab5b243076ac469a4fd56534164165c031",
          "message": "Merge pull request #917 from LoveDaisy/goal/clarify-linear-sky-blur-near-sun-grazing\n\nClarify linear sky blur near Sun grazing",
          "timestamp": "2026-12-27T21:58:13+08:00",
          "tree_id": "1f748fedba14268291200db86457e8a7d28e91bc",
          "url": "https://github.com/LoveDaisy/Lumice/commit/ef2468ab5b243076ac469a4fd56534164165c031"
        },
        "date": 1798380207453,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 88.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.6,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 92.7,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "deace04887b9b607d76a2338761e0c26e89a39f7",
          "message": "Merge pull request #913 from LoveDaisy/goal/recover-direct-lamp-energy-in-crystal-mixtures\n\nRecover direct Lamp energy in crystal mixtures",
          "timestamp": "2026-12-27T22:20:16+08:00",
          "tree_id": "97174f3e0ef704f67f446266ac4f5e6db31bda17",
          "url": "https://github.com/LoveDaisy/Lumice/commit/deace04887b9b607d76a2338761e0c26e89a39f7"
        },
        "date": 1798381594054,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 73.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.5,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.6,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 91.3,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "385bad59b2fe29ae8a681cb4529516070a07a185",
          "message": "Merge pull request #921 from LoveDaisy/goal/avoid-unused-cuda-continuation-and-staging-alloc\n\nAvoid unused CUDA continuation and staging allocations",
          "timestamp": "2026-12-27T23:06:50+08:00",
          "tree_id": "1ca81bc322d4c25baf0f50426c93c14ee403077f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/385bad59b2fe29ae8a681cb4529516070a07a185"
        },
        "date": 1798384292989,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 89.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.9,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.6,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "fd16917aeeca8aee715f1732ada20d4a92cfa376",
          "message": "Merge pull request #919 from LoveDaisy/goal/stream-complete-selected-lamp-contributions-with\n\nStream complete selected Lamp contributions with bounded memory",
          "timestamp": "2026-12-27T23:27:39+08:00",
          "tree_id": "6a364e10fb0326c342f26478a5b20113dfd3d7b0",
          "url": "https://github.com/LoveDaisy/Lumice/commit/fd16917aeeca8aee715f1732ada20d4a92cfa376"
        },
        "date": 1798385734064,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 77.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.3,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 92.7,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0a3984263a4bc83d07b96c950dd74b27874de993",
          "message": "Merge pull request #914 from LoveDaisy/goal/trace-finite-distance-lamp-outline-geometry\n\nTrace finite-distance Lamp outline geometry",
          "timestamp": "2026-12-28T00:06:00+08:00",
          "tree_id": "8c9e6ef9c3ba901710856e8062f7314930fe3f8d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0a3984263a4bc83d07b96c950dd74b27874de993"
        },
        "date": 1798387737068,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 84.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.1,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 92.8,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "77bef50cd0ed0fd90c447a72ce10c3f094b4af9e",
          "message": "Merge pull request #918 from LoveDaisy/goal/unify-signed-zero-lamp-atlas-seam-bins\n\nFix exact signed-zero Lamp atlas seam bins",
          "timestamp": "2026-12-28T00:47:16+08:00",
          "tree_id": "021d932774faced4074604b7ffc955a5eca999f3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/77bef50cd0ed0fd90c447a72ce10c3f094b4af9e"
        },
        "date": 1798390205541,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 87,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.8,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.7,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "83d0d69b0ce6be8d16616e8db625f4be282aa255",
          "message": "Merge pull request #920 from LoveDaisy/goal/restore-seeded-replay-after-cached-gaussian-draw\n\nRestore fixed-seed replay after Gaussian sampling",
          "timestamp": "2026-12-28T01:52:38+08:00",
          "tree_id": "474fd97a23abd497dd974275445b736e1d8e3bc5",
          "url": "https://github.com/LoveDaisy/Lumice/commit/83d0d69b0ce6be8d16616e8db625f4be282aa255"
        },
        "date": 1798394113110,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 78.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.4,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.2,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "e43389ba62ff0f3d671b4430ce264b1f95e789c4",
          "message": "Merge pull request #922 from LoveDaisy/ci/rebalance-macos-e2e-slow\n\nci: rebalance macOS e2e-slow legs, add ccache, and gate Phase 2 perf to push",
          "timestamp": "2026-12-29T17:31:00+08:00",
          "tree_id": "42457e2031961d6bfd64bc908ab9907b47db77e8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e43389ba62ff0f3d671b4430ce264b1f95e789c4"
        },
        "date": 1798536977970,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 87.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.1,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.6,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "a06f7ca2c8284b0a312f7073b17e2f155d281e71",
          "message": "Merge pull request #923 from LoveDaisy/workflow/remove-inner-and-slim-local-verification\n\nworkflow: retire test.sh inner and simplify local verification policy",
          "timestamp": "2026-12-29T17:45:03+08:00",
          "tree_id": "3aa690bee552b44c3ab0dbb97b033b8b19c68bff",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a06f7ca2c8284b0a312f7073b17e2f155d281e71"
        },
        "date": 1798537691300,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 86.7,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.5,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.4,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "70909881772e50d85294089a7ddf7e9a418684a2",
          "message": "Merge pull request #924 from LoveDaisy/goal/fix-off-by-one-continuation-drop-in-dual-layer-m\n\nFix off-by-one continuation drop in dual-layer max_hits=1 Sun",
          "timestamp": "2026-12-29T19:07:12+08:00",
          "tree_id": "497b2d757929eb1999671da24d8fad61e1e092ff",
          "url": "https://github.com/LoveDaisy/Lumice/commit/70909881772e50d85294089a7ddf7e9a418684a2"
        },
        "date": 1798542630619,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 70.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.5,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 95.2,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "1b6f0fb5b08339c7fa1fb191f5bf7b6bcc05cf74",
          "message": "Merge pull request #926 from LoveDaisy/goal/restore-direct-lamp-energy-for-parry-pyramid-and\n\nRestore direct Lamp energy for Parry, pyramid, and random crystals",
          "timestamp": "2026-12-29T19:45:15+08:00",
          "tree_id": "2734ea936d978122bc5530c60f35d12d141461fc",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1b6f0fb5b08339c7fa1fb191f5bf7b6bcc05cf74"
        },
        "date": 1798545456531,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 91.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.5,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "a52cb22f5de435e8c05e20f45563f0d9a8b17f9a",
          "message": "Merge pull request #927 from LoveDaisy/ci/register-parity-cold-metal-and-drain-timeout\n\nci: register parity cold-Metal warm-up baselines and widen drain timeout",
          "timestamp": "2026-12-29T20:03:49+08:00",
          "tree_id": "746a8a7b36f1572a849c130063844c9e8d7fde12",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a52cb22f5de435e8c05e20f45563f0d9a8b17f9a"
        },
        "date": 1798546023370,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 86.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.1,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.1,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "e73d439c50de015bd7d18dd535241215f29f90ab",
          "message": "Merge pull request #928 from LoveDaisy/ci/metal-session-warmup-fixture\n\nci: isolate macOS Metal warm-up in a session fixture and prune cold-start registry entries",
          "timestamp": "2026-12-29T20:56:25+08:00",
          "tree_id": "72627b8fa888bf8e1f89d3edd1aa9aed99ec7f3f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e73d439c50de015bd7d18dd535241215f29f90ab"
        },
        "date": 1798549220650,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 84,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.4,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 91.4,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "db938c5ba8a6356f4ecdecda3109ef99e34558cf",
          "message": "Merge pull request #929 from LoveDaisy/ci/enforce-linear-pr-history\n\nci: enforce linear rebase-only PR history in CI and local merge hooks",
          "timestamp": "2026-12-29T21:07:30+08:00",
          "tree_id": "46e071b1f58fd2d10450311901706d7522f09441",
          "url": "https://github.com/LoveDaisy/Lumice/commit/db938c5ba8a6356f4ecdecda3109ef99e34558cf"
        },
        "date": 1798549836617,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 82.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.4,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 92.6,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "91fb10ee359a4e9c35947afd26f328581e92cb28",
          "message": "Merge pull request #925 from LoveDaisy/goal/add-lamp-outline-overlay-to-analyze-gui\n\nAdd Lamp Outline overlay to Analyze GUI",
          "timestamp": "2026-12-29T21:25:28+08:00",
          "tree_id": "bf0e1d495d38cb9eabea90315c8384ee79480fa3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/91fb10ee359a4e9c35947afd26f328581e92cb28"
        },
        "date": 1798550933012,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 95.7,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.5,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.2,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 91.8,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "a287ad869d49f4fd8f1529a8b78398196f1848a0",
          "message": "Merge pull request #930 from LoveDaisy/goal/cut-release-5-2-3\n\nCut release 5.2.3",
          "timestamp": "2026-12-29T21:56:20+08:00",
          "tree_id": "b48ae272993202d6bdabb366fb53853aa30d543b",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a287ad869d49f4fd8f1529a8b78398196f1848a0"
        },
        "date": 1798552764384,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 98.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 91.9,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 92.8,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "15060a7872a13539e7b406e527c94402b22bbc5b",
          "message": "Merge pull request #931 from LoveDaisy/ci/slim-metal-cold-start-e2e\n\nci(test): hoist Metal session warm-up and cut redundant cold-start subprocesses",
          "timestamp": "2026-12-29T23:35:29+08:00",
          "tree_id": "ac331e2ce0c257832cb3f6087d74c4982661a25d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/15060a7872a13539e7b406e527c94402b22bbc5b"
        },
        "date": 1798558697475,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 80.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.9,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 92.4,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "1df569497a70845a3538fe62508be0dcec70d57c",
          "message": "Merge pull request #932 from LoveDaisy/goal/aggressively-trim-redundant-slow-e2e-cases-in-te\n\nAggressively trim redundant slow E2E cases in test_divergent_light_parity.py",
          "timestamp": "2026-12-30T00:25:47+08:00",
          "tree_id": "ef6a754c9aefb9544427f5c14fbd3aa7b0fe0e91",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1df569497a70845a3538fe62508be0dcec70d57c"
        },
        "date": 1798561731203,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 89.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 98.3,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "2f55a652c4a112e2192945f1d559060b8e8475a6",
          "message": "Merge pull request #933 from LoveDaisy/goal/move-metal-throughput-tracking-to-bench-ipo-gh-p\n\nMove Metal throughput tracking to bench-ipo gh-pages and retire CI Phase 2",
          "timestamp": "2026-12-30T01:00:44+08:00",
          "tree_id": "60b7d1018c658c1b3de57882431cf87a320b5086",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2f55a652c4a112e2192945f1d559060b8e8475a6"
        },
        "date": 1798563880042,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 82,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.5,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.1,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "6f6912c78b317a462daa85aaa583a88f98382313",
          "message": "Merge pull request #934 from LoveDaisy/goal/run-globe-far-side-parity-in-process-to-avoid-co\n\nRun globe far-side parity in-process to avoid cold Metal CLI startup",
          "timestamp": "2026-12-30T01:36:11+08:00",
          "tree_id": "89c0abe71ad556fbf3083bcd9971ff7daa059ed2",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6f6912c78b317a462daa85aaa583a88f98382313"
        },
        "date": 1798565953160,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 95.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.8,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.3,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0db913308b4353ac23d09701d9061ab6807fb51a",
          "message": "Merge pull request #939 from LoveDaisy/goal/fix-gui-analyze-doc-facts-and-deduplicate-analyz\n\nFix GUI/Analyze doc facts and deduplicate Analyze prose (EN/ZH)",
          "timestamp": "2026-12-30T09:24:59+08:00",
          "tree_id": "0fc5ed63c51564f0e68fd5f2d32ec2ecd0fa36c1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0db913308b4353ac23d09701d9061ab6807fb51a"
        },
        "date": 1798594139722,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 85.7,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 100,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.5,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "f73123290851acc31ae1a6392204cf74114d5cad",
          "message": "Merge pull request #940 from LoveDaisy/goal/fix-factual-errors-and-drift-in-configuration-do\n\nFix factual errors and drift in configuration docs (EN/ZH)",
          "timestamp": "2026-12-30T09:36:24+08:00",
          "tree_id": "a9c4d6c6569957062a48142cc67db3c910ac5894",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f73123290851acc31ae1a6392204cf74114d5cad"
        },
        "date": 1798594748378,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 85.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.2,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 91.7,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "b1a98e4cbd0a33945de74a1d6bde3a101326254a",
          "message": "Merge pull request #941 from LoveDaisy/goal/fix-factual-errors-across-landing-pages-and-user\n\nFix factual errors across landing pages and user manual (EN/ZH)",
          "timestamp": "2026-12-30T09:50:09+08:00",
          "tree_id": "24fdbbda78d0e8f23aa996c6670405fac22d0cc1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b1a98e4cbd0a33945de74a1d6bde3a101326254a"
        },
        "date": 1798595631172,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 78.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 96.9,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 92.9,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0373f466f18b9f11bc64e83f40ed35c92b41da8b",
          "message": "Merge pull request #942 from LoveDaisy/goal/consolidate-presenter-test-boundary-analyze-help\n\nConsolidate presenter test boundary, Analyze helpers, and quick scope",
          "timestamp": "2026-12-30T10:04:26+08:00",
          "tree_id": "f58f8630ed6366e249b5ea6b602a4e43b5638fa3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0373f466f18b9f11bc64e83f40ed35c92b41da8b"
        },
        "date": 1798596442233,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 89.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.9,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 95.3,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "5823a5503335cab666daa352e9db8c4fa8624c7a",
          "message": "Merge pull request #943 from LoveDaisy/goal/fix-cli-config-error-reporting-ray-num-validatio\n\nFix CLI config error reporting, ray_num validation, and help text",
          "timestamp": "2026-12-30T10:42:32+08:00",
          "tree_id": "feddc3aa9f607a66d9e56d041442f0671b926f5c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/5823a5503335cab666daa352e9db8c4fa8624c7a"
        },
        "date": 1798598797328,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 77.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.5,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.4,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "99182b5a18188b90beb06c3e58766329a7252785",
          "message": "Merge pull request #944 from LoveDaisy/goal/add-fast-pytest-mechanical-guard-for-doc-json-bl\n\nAdd fast pytest mechanical guard for doc JSON blocks and constants",
          "timestamp": "2026-12-30T11:12:08+08:00",
          "tree_id": "fd6cd05a2e051d934111725a1e61424b433262ee",
          "url": "https://github.com/LoveDaisy/Lumice/commit/99182b5a18188b90beb06c3e58766329a7252785"
        },
        "date": 1798600580482,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 91.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 96.7,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.7,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "21911e40ddbca2947c1391308f12ca22520105fc",
          "message": "Merge pull request #945 from LoveDaisy/goal/sync-post-943-cli-doc-notes-and-guard-faq-json-b\n\nSync post-#943 CLI doc notes and guard FAQ JSON blocks",
          "timestamp": "2026-12-30T11:36:02+08:00",
          "tree_id": "bea80ebde509f171bb15fac97484547e9f0fc497",
          "url": "https://github.com/LoveDaisy/Lumice/commit/21911e40ddbca2947c1391308f12ca22520105fc"
        },
        "date": 1798601994274,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 84.7,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.9,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.4,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "1144bbf200582a207d6c5332e8a5e687bb499692",
          "message": "Merge pull request #946 from LoveDaisy/goal/refactor-analyzeruntime-onto-unified-derivedquer\n\nRefactor AnalyzeRuntime onto unified DerivedQueryNode model",
          "timestamp": "2026-12-30T12:39:44+08:00",
          "tree_id": "31ea36774e2c1135f081ee8336441c69d8f3be22",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1144bbf200582a207d6c5332e8a5e687bb499692"
        },
        "date": 1798605786551,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 95.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.2,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 95.6,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "4129b3e5f03c4e1a7846e25b317ae1675034ed70",
          "message": "Merge pull request #947 from LoveDaisy/goal/expose-scene-backed-spatial-lamp-query-c-api-in\n\nExpose scene-backed spatial Lamp query C API in lumice_query.h",
          "timestamp": "2026-12-30T13:41:46+08:00",
          "tree_id": "008755b1ff32037a5dc29d5a235b76c131b131a9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/4129b3e5f03c4e1a7846e25b317ae1675034ed70"
        },
        "date": 1798609554942,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 79.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.8,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 90.8,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0937529995c6acb2704b3b9c21baba494ad726db",
          "message": "Merge pull request #948 from LoveDaisy/goal/unify-analyze-sky-raster-layout-and-capability-d\n\nUnify Analyze sky raster layout and capability-driven Inspector shell",
          "timestamp": "2026-12-30T14:59:44+08:00",
          "tree_id": "423a1b8e4d99d41379e451936d0c601c396b1f9b",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0937529995c6acb2704b3b9c21baba494ad726db"
        },
        "date": 1798614165803,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 98.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 96.3,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.2,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "1883014152dc800ddd2fa8495157e52af2c2d4f7",
          "message": "Merge pull request #949 from LoveDaisy/goal/wire-selected-lamp-mc-sky-preview-into-analyze\n\nWire selected Lamp MC sky preview into Analyze",
          "timestamp": "2026-12-30T17:27:40+08:00",
          "tree_id": "f727b190ea992f1e8c7442d27dc956d0ef5173f6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1883014152dc800ddd2fa8495157e52af2c2d4f7"
        },
        "date": 1798623114578,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 94.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.8,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "af6754bd8e9501e31619b1e7963e74088b82ba66",
          "message": "Merge pull request #950 from LoveDaisy/goal/add-implot-lamp-distance-profile-and-brushing-in\n\nAdd ImPlot Lamp distance profile and brushing in Inspector",
          "timestamp": "2026-12-30T19:04:16+08:00",
          "tree_id": "7b4185e929d9370ced5d36f53d95d8ce1958d30f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/af6754bd8e9501e31619b1e7963e74088b82ba66"
        },
        "date": 1798628845088,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 95.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.6,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 92.2,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "96402e69fb857ee156fff9b035a8fc95e79a9c08",
          "message": "Merge pull request #951 from LoveDaisy/goal/expose-lamp-distance-extent-and-256x128-sky-grid\n\nExpose Lamp distance extent and 256x128 sky grid",
          "timestamp": "2027-01-01T00:03:17+08:00",
          "tree_id": "a279c3a90bb4ad38b24bf80b5b44fe54e17c75b4",
          "url": "https://github.com/LoveDaisy/Lumice/commit/96402e69fb857ee156fff9b035a8fc95e79a9c08"
        },
        "date": 1798733239524,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 91.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.7,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.9,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.4,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "fd74d5e81ba921455cf26ae0512fb621ac986108",
          "message": "Merge pull request #952 from LoveDaisy/goal/align-lamp-inspector-ux-whole-sky-scope-adaptive\n\nAlign Lamp Inspector UX, Whole-Sky scope, adaptive bins, and smooth 256x128 preview",
          "timestamp": "2027-01-01T01:47:42+08:00",
          "tree_id": "bb6fd8aca8402fc1eda3f2dfe67b084b098bf0b3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/fd74d5e81ba921455cf26ae0512fb621ac986108"
        },
        "date": 1798739473492,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 83.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.7,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "87af459bcf243e132701d79593ef53a9d87adcb3",
          "message": "Merge pull request #953 from LoveDaisy/goal/keep-lamp-distance-profiles-independent-of-range\n\nKeep Lamp distance profiles independent of range filters",
          "timestamp": "2027-01-01T03:30:19+08:00",
          "tree_id": "b231cadeb51efda65006a32610f1389f5133a3da",
          "url": "https://github.com/LoveDaisy/Lumice/commit/87af459bcf243e132701d79593ef53a9d87adcb3"
        },
        "date": 1798745652917,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 81.7,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.4,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.1,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "a02fd98b36e47ebd64e2a08d94f64c0d27afaa4c",
          "message": "Merge pull request #958 from LoveDaisy/goal/stabilize-lamp-path-selection-and-clarify-outlin\n\nStabilize Lamp path selection and clarify outline legends",
          "timestamp": "2027-01-01T06:59:50+08:00",
          "tree_id": "73b9105d085d331dd6546ee4d75f38e41959b1cb",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a02fd98b36e47ebd64e2a08d94f64c0d27afaa4c"
        },
        "date": 1798758154253,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 86.7,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.2,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 92.7,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "6bae9a1732430b88fb5439a40aae33512de0fcf3",
          "message": "Merge pull request #959 from LoveDaisy/goal/extend-street-lamp-distance-controls-to-kilometr\n\nExtend street lamp distance controls to kilometre scales",
          "timestamp": "2027-01-01T07:33:43+08:00",
          "tree_id": "4d8b7dbd7baa148070a09de53dc431b6da67fd2f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6bae9a1732430b88fb5439a40aae33512de0fcf3"
        },
        "date": 1798760217921,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 92.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.8,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.5,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "27f32b19014497a68db03d74aefd45fc613e23e7",
          "message": "Merge pull request #960 from LoveDaisy/goal/keep-lamp-inspector-open-across-repeated-analysi\n\nKeep Lamp Inspector open across repeated analysis runs",
          "timestamp": "2027-01-01T08:20:30+08:00",
          "tree_id": "1e0674adf83f2ad1d969efcb6b221f5ae75947b8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/27f32b19014497a68db03d74aefd45fc613e23e7"
        },
        "date": 1798763004842,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 97.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 91.5,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "3695c7bcc2b2d080f895c4f60ccd7dbb80632512",
          "message": "Merge pull request #961 from LoveDaisy/goal/document-gui-automation-input-troubleshooting\n\nDocument GUI automation input troubleshooting",
          "timestamp": "2027-01-01T09:17:19+08:00",
          "tree_id": "5ff2150ceba55b9d0419e53449ed0b1c0e6a8f44",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3695c7bcc2b2d080f895c4f60ccd7dbb80632512"
        },
        "date": 1798766395998,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 84,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.5,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 96.1,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 96,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "00dd2eeb6d3e21392b07644816e18a90d253a6da",
          "message": "Merge pull request #962 from LoveDaisy/goal/prevent-gui-startup-from-clobbering-user-logs\n\nPrevent GUI startup from clobbering user logs",
          "timestamp": "2027-01-01T10:09:52+08:00",
          "tree_id": "8215446370a0ba2b99fb94cd50612869478c113d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/00dd2eeb6d3e21392b07644816e18a90d253a6da"
        },
        "date": 1798769578812,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 81.5,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.5,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.1,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "378bf5734431c918df54533f43edf9e2186c8fc6",
          "message": "Merge pull request #963 from LoveDaisy/goal/enable-direct-distance-sweeping-with-comparable\n\nEnable direct distance sweeping with comparable Lamp heatmaps",
          "timestamp": "2027-01-01T10:31:08+08:00",
          "tree_id": "c9a207e15ed15d6cb22ecea6fe121a4d4d323ef9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/378bf5734431c918df54533f43edf9e2186c8fc6"
        },
        "date": 1798770850880,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 91.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 94.1,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.5,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "51b488a7c870a402a2a116f7b2cce88f42312d2b",
          "message": "Merge pull request #964 from LoveDaisy/goal/bound-lamp-path-analysis-and-correct-random-orie\n\nBound Lamp path analysis and correct Random orientation handling",
          "timestamp": "2027-01-01T14:43:57+08:00",
          "tree_id": "f9f342576620d9aced16da13a52fe7b8e857e847",
          "url": "https://github.com/LoveDaisy/Lumice/commit/51b488a7c870a402a2a116f7b2cce88f42312d2b"
        },
        "date": 1798786085137,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 72.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.7,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.5,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.4,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "eee4bce77dd6f34758e7bc6b5176999ce933e793",
          "message": "Merge pull request #965 from LoveDaisy/goal/preserve-lamp-inspection-and-uninterrupted-roi-g\n\nPreserve Lamp inspection and ROI gesture ownership across changes",
          "timestamp": "2027-01-01T15:27:29+08:00",
          "tree_id": "ccc04a04ba809f70a8e0d1ccdba54da1789bb8a5",
          "url": "https://github.com/LoveDaisy/Lumice/commit/eee4bce77dd6f34758e7bc6b5176999ce933e793"
        },
        "date": 1798788635972,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 90.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 95.1,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 92.1,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "204afe6360efcfbef60ae8676918d0dbd145d893",
          "message": "Merge pull request #966 from LoveDaisy/goal/distinguish-lamp-distance-selections-and-simplif\n\nClarify Lamp distance selections and simplify uncertainty display",
          "timestamp": "2027-01-01T16:01:50+08:00",
          "tree_id": "22c11e0c70933c5d1df320062f9cdff70cee352a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/204afe6360efcfbef60ae8676918d0dbd145d893"
        },
        "date": 1798790691898,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 74.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.9,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.2,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0d159632814bb33ffc052703a795da05884015e8",
          "message": "Merge pull request #968 from LoveDaisy/goal/clarify-kilometre-scale-lamp-geometry-and-beam-i\n\nClarify kilometre-scale lamp geometry and beam illustrations",
          "timestamp": "2027-01-01T16:58:55+08:00",
          "tree_id": "be2a064b0cf2e6fcb829edd22f53de13f19c2052",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0d159632814bb33ffc052703a795da05884015e8"
        },
        "date": 1798794232629,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 64.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 95.9,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "20f0fbff551a67b7dce4ee6721234ded7bca0928",
          "message": "Merge pull request #967 from LoveDaisy/goal/keep-lamp-sky-visible-and-clarify-analysis-statu\n\nKeep Lamp sky visible and clarify analysis status",
          "timestamp": "2027-01-01T17:52:44+08:00",
          "tree_id": "ff3b7c2f0ce704cc1a1aa360d604c894c03ad32c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/20f0fbff551a67b7dce4ee6721234ded7bca0928"
        },
        "date": 1798797351324,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 82.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.5,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.2,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 92.1,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "d54e894e5476ffac6de21868eb195ebeab6695df",
          "message": "Merge pull request #969 from LoveDaisy/goal/add-render-rays-clean-examples-and-bundle-into-r\n\nAdd render --rays, clean examples, and bundle into releases",
          "timestamp": "2027-01-02T03:09:10+08:00",
          "tree_id": "f10b055eae11a3ac01d35296810268ec4052a913",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d54e894e5476ffac6de21868eb195ebeab6695df"
        },
        "date": 1798830743107,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 89.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.2,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "8eea5918fe9ffec6e3fb0425536021b01eced6a5",
          "message": "Merge pull request #970 from LoveDaisy/goal/overhaul-user-manual-prebuilt-path-concepts-and\n\nOverhaul user manual: prebuilt path, concepts, and Recipe 3",
          "timestamp": "2027-01-02T03:40:57+08:00",
          "tree_id": "27d037fe1f93995d81736858ac2e87a45539a9da",
          "url": "https://github.com/LoveDaisy/Lumice/commit/8eea5918fe9ffec6e3fb0425536021b01eced6a5"
        },
        "date": 1798832652117,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 79.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.2,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.7,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "b379cf54e138b7ee1cae38a5aa08a01ddb3102a0",
          "message": "Merge pull request #971 from LoveDaisy/goal/add-3d-spatial-density-and-box-brushing-to-lamp\n\nAdd 3D spatial density and box brushing to Lamp Inspector",
          "timestamp": "2027-01-02T03:55:34+08:00",
          "tree_id": "8094f87c5780a7bcdc0f7673d9202386d8b005b1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b379cf54e138b7ee1cae38a5aa08a01ddb3102a0"
        },
        "date": 1798833517381,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 98.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.4,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 92.7,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "42fd55bf8781e13ceb84277a9ab55aa006fc5e47",
          "message": "Merge pull request #972 from LoveDaisy/goal/add-lamp-sample-picking-and-3d-crystal-inspectio\n\nAdd Lamp sample picking and 3D crystal inspection",
          "timestamp": "2027-01-02T05:05:17+08:00",
          "tree_id": "7d81146c2b783a48e76dd6bc273978cd4c92536e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/42fd55bf8781e13ceb84277a9ab55aa006fc5e47"
        },
        "date": 1798837792741,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 87.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.8,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 95.4,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "44610de65f5f019bb62dd4899e39a3a5e39ac272",
          "message": "Merge pull request #973 from LoveDaisy/goal/fix-lamp-eye-view-projection-sign-and-bare-imgui\n\nFix Lamp Eye-view projection sign and bare-ImGui binary diff crash",
          "timestamp": "2027-01-02T06:08:16+08:00",
          "tree_id": "64dc1f75659aa80e06cf1a0aa82e5d3be8888e0a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/44610de65f5f019bb62dd4899e39a3a5e39ac272"
        },
        "date": 1798841537175,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 77.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.7,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 92.5,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "1544b4a4d04859a56949e1a84cb2b94a999cf682",
          "message": "Merge pull request #974 from LoveDaisy/goal/rewrite-analyze-manual-ch-06-and-regenerate-all\n\ndocs: rewrite Analyze manual ch.06 and regenerate v5.3.0 figures",
          "timestamp": "2027-01-02T08:37:07+08:00",
          "tree_id": "17cf11ab37103d11602c74b40ecac22d55576fed",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1544b4a4d04859a56949e1a84cb2b94a999cf682"
        },
        "date": 1798850430681,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 71.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.1,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.4,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "9f39ce10612bc82d484b99ca8ad427eaa5e177d7",
          "message": "Merge pull request #975 from LoveDaisy/goal/polish-lamp-inspector-layout-sample-pane-and-out\n\nPolish Lamp Inspector layout, sample pane, and outline clarity",
          "timestamp": "2027-01-02T10:02:40+08:00",
          "tree_id": "25aac72e1961fbf66b52349585551112d2e9a198",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9f39ce10612bc82d484b99ca8ad427eaa5e177d7"
        },
        "date": 1798855572823,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 89.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.9,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.2,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "54ab2a073bd505191dd3637cb909ae823b21e37a",
          "message": "Merge pull request #976 from LoveDaisy/goal/fix-3d-density-orbit-drag-direction-and-unify-in\n\nFix 3D Density orbit drag direction and unify Inspector default size",
          "timestamp": "2027-01-02T11:44:13+08:00",
          "tree_id": "51676017687ebc9b42f66d211abd1b9f23757327",
          "url": "https://github.com/LoveDaisy/Lumice/commit/54ab2a073bd505191dd3637cb909ae823b21e37a"
        },
        "date": 1798861644369,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 74.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.8,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.6,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "8211e487c24a47ecbdf22de0e71905fb9fe33a0f",
          "message": "Merge pull request #977 from LoveDaisy/goal/refresh-five-lamp-analyze-documentation-figures\n\ndocs: refresh five Lamp Analyze figures for polished UI",
          "timestamp": "2027-01-02T12:14:49+08:00",
          "tree_id": "23e3ff2a7f94b354dfba5922843f6e08d858382a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/8211e487c24a47ecbdf22de0e71905fb9fe33a0f"
        },
        "date": 1798863487029,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 76.5,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.3,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "75882e67c90ae9ac852d6ef162abf0600850cf05",
          "message": "Merge pull request #978 from LoveDaisy/goal/cut-release-5-3-0\n\nCut release 5.3.0",
          "timestamp": "2027-01-02T12:33:35+08:00",
          "tree_id": "371607d11950196a1e271804b67aeadc4a367eec",
          "url": "https://github.com/LoveDaisy/Lumice/commit/75882e67c90ae9ac852d6ef162abf0600850cf05"
        },
        "date": 1798864671229,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 85,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.7,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.4,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "15fd6762b658d91207b2048c8b8756449eb6bb99",
          "message": "Merge pull request #979 from LoveDaisy/goal/allow-bundled-examples-and-quickstart-in-windows\n\nAllow bundled examples and QUICKSTART in Windows package check",
          "timestamp": "2027-01-02T13:14:58+08:00",
          "tree_id": "87996bc60843209ca5b140a18fb2e6f5a77375ae",
          "url": "https://github.com/LoveDaisy/Lumice/commit/15fd6762b658d91207b2048c8b8756449eb6bb99"
        },
        "date": 1798867069496,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 75.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 96.9,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 89,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "97956004f12baaf26f60a798ea638246989a551e",
          "message": "Merge pull request #981 from LoveDaisy/goal/prune-obsolete-scripts-unasserted-gui-captures-a\n\nPrune obsolete scripts, unasserted GUI captures, and add anti-bloat rules",
          "timestamp": "2027-01-02T17:30:54+08:00",
          "tree_id": "cdc587a9a55ba30551b9a97d5bc2732736060c62",
          "url": "https://github.com/LoveDaisy/Lumice/commit/97956004f12baaf26f60a798ea638246989a551e"
        },
        "date": 1798882429049,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 75,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 101.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.1,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.8,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "3bf12bcf482c12f19a598478720fc36af6caceb8",
          "message": "Merge pull request #980 from LoveDaisy/goal/remove-dead-core-code-and-share-filter-shared-h\n\nRemove dead core code and share filter_shared.h in MSL",
          "timestamp": "2027-01-02T17:57:43+08:00",
          "tree_id": "cd8bd10567b5380b2abf091ab8ba546e216b9806",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3bf12bcf482c12f19a598478720fc36af6caceb8"
        },
        "date": 1798884464964,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 93.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.5,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 92.4,
            "unit": "%"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "e83a3486186f30d13c0cd083d437654c3d869b25",
          "message": "Merge pull request #982 from LoveDaisy/goal/consolidate-lumice-scene-c-abi-onto-canonical-co\n\nConsolidate LUMICE_Scene C ABI onto canonical Core JSON",
          "timestamp": "2027-01-02T18:33:17+08:00",
          "tree_id": "df8e8f8b34d04d938a5de2c11c2e86121947f697",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e83a3486186f30d13c0cd083d437654c3d869b25"
        },
        "date": 1798886227237,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 91.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.9,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.4,
            "unit": "%"
          }
        ]
      }
    ],
    "Metal GPU Throughput": [
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "2f55a652c4a112e2192945f1d559060b8e8475a6",
          "message": "Merge pull request #933 from LoveDaisy/goal/move-metal-throughput-tracking-to-bench-ipo-gh-p\n\nMove Metal throughput tracking to bench-ipo gh-pages and retire CI Phase 2",
          "timestamp": "2026-12-30T01:00:44+08:00",
          "tree_id": "60b7d1018c658c1b3de57882431cf87a320b5086",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2f55a652c4a112e2192945f1d559060b8e8475a6"
        },
        "date": 1798563883280,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 8016139,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "6f6912c78b317a462daa85aaa583a88f98382313",
          "message": "Merge pull request #934 from LoveDaisy/goal/run-globe-far-side-parity-in-process-to-avoid-co\n\nRun globe far-side parity in-process to avoid cold Metal CLI startup",
          "timestamp": "2026-12-30T01:36:11+08:00",
          "tree_id": "89c0abe71ad556fbf3083bcd9971ff7daa059ed2",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6f6912c78b317a462daa85aaa583a88f98382313"
        },
        "date": 1798565955854,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 9683312,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0db913308b4353ac23d09701d9061ab6807fb51a",
          "message": "Merge pull request #939 from LoveDaisy/goal/fix-gui-analyze-doc-facts-and-deduplicate-analyz\n\nFix GUI/Analyze doc facts and deduplicate Analyze prose (EN/ZH)",
          "timestamp": "2026-12-30T09:24:59+08:00",
          "tree_id": "0fc5ed63c51564f0e68fd5f2d32ec2ecd0fa36c1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0db913308b4353ac23d09701d9061ab6807fb51a"
        },
        "date": 1798594142155,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 9285060.8,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "f73123290851acc31ae1a6392204cf74114d5cad",
          "message": "Merge pull request #940 from LoveDaisy/goal/fix-factual-errors-and-drift-in-configuration-do\n\nFix factual errors and drift in configuration docs (EN/ZH)",
          "timestamp": "2026-12-30T09:36:24+08:00",
          "tree_id": "a9c4d6c6569957062a48142cc67db3c910ac5894",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f73123290851acc31ae1a6392204cf74114d5cad"
        },
        "date": 1798594750854,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 10423987.7,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "b1a98e4cbd0a33945de74a1d6bde3a101326254a",
          "message": "Merge pull request #941 from LoveDaisy/goal/fix-factual-errors-across-landing-pages-and-user\n\nFix factual errors across landing pages and user manual (EN/ZH)",
          "timestamp": "2026-12-30T09:50:09+08:00",
          "tree_id": "24fdbbda78d0e8f23aa996c6670405fac22d0cc1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b1a98e4cbd0a33945de74a1d6bde3a101326254a"
        },
        "date": 1798595633567,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 8511748.9,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0373f466f18b9f11bc64e83f40ed35c92b41da8b",
          "message": "Merge pull request #942 from LoveDaisy/goal/consolidate-presenter-test-boundary-analyze-help\n\nConsolidate presenter test boundary, Analyze helpers, and quick scope",
          "timestamp": "2026-12-30T10:04:26+08:00",
          "tree_id": "f58f8630ed6366e249b5ea6b602a4e43b5638fa3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0373f466f18b9f11bc64e83f40ed35c92b41da8b"
        },
        "date": 1798596445298,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 7997071.8,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "5823a5503335cab666daa352e9db8c4fa8624c7a",
          "message": "Merge pull request #943 from LoveDaisy/goal/fix-cli-config-error-reporting-ray-num-validatio\n\nFix CLI config error reporting, ray_num validation, and help text",
          "timestamp": "2026-12-30T10:42:32+08:00",
          "tree_id": "feddc3aa9f607a66d9e56d041442f0671b926f5c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/5823a5503335cab666daa352e9db8c4fa8624c7a"
        },
        "date": 1798598799930,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 5395799.2,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "99182b5a18188b90beb06c3e58766329a7252785",
          "message": "Merge pull request #944 from LoveDaisy/goal/add-fast-pytest-mechanical-guard-for-doc-json-bl\n\nAdd fast pytest mechanical guard for doc JSON blocks and constants",
          "timestamp": "2026-12-30T11:12:08+08:00",
          "tree_id": "fd6cd05a2e051d934111725a1e61424b433262ee",
          "url": "https://github.com/LoveDaisy/Lumice/commit/99182b5a18188b90beb06c3e58766329a7252785"
        },
        "date": 1798600583006,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 7436041.5,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "21911e40ddbca2947c1391308f12ca22520105fc",
          "message": "Merge pull request #945 from LoveDaisy/goal/sync-post-943-cli-doc-notes-and-guard-faq-json-b\n\nSync post-#943 CLI doc notes and guard FAQ JSON blocks",
          "timestamp": "2026-12-30T11:36:02+08:00",
          "tree_id": "bea80ebde509f171bb15fac97484547e9f0fc497",
          "url": "https://github.com/LoveDaisy/Lumice/commit/21911e40ddbca2947c1391308f12ca22520105fc"
        },
        "date": 1798601997034,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 7286628.9,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "1144bbf200582a207d6c5332e8a5e687bb499692",
          "message": "Merge pull request #946 from LoveDaisy/goal/refactor-analyzeruntime-onto-unified-derivedquer\n\nRefactor AnalyzeRuntime onto unified DerivedQueryNode model",
          "timestamp": "2026-12-30T12:39:44+08:00",
          "tree_id": "31ea36774e2c1135f081ee8336441c69d8f3be22",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1144bbf200582a207d6c5332e8a5e687bb499692"
        },
        "date": 1798605788892,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 7430276.9,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "4129b3e5f03c4e1a7846e25b317ae1675034ed70",
          "message": "Merge pull request #947 from LoveDaisy/goal/expose-scene-backed-spatial-lamp-query-c-api-in\n\nExpose scene-backed spatial Lamp query C API in lumice_query.h",
          "timestamp": "2026-12-30T13:41:46+08:00",
          "tree_id": "008755b1ff32037a5dc29d5a235b76c131b131a9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/4129b3e5f03c4e1a7846e25b317ae1675034ed70"
        },
        "date": 1798609557696,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 8146133.3,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0937529995c6acb2704b3b9c21baba494ad726db",
          "message": "Merge pull request #948 from LoveDaisy/goal/unify-analyze-sky-raster-layout-and-capability-d\n\nUnify Analyze sky raster layout and capability-driven Inspector shell",
          "timestamp": "2026-12-30T14:59:44+08:00",
          "tree_id": "423a1b8e4d99d41379e451936d0c601c396b1f9b",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0937529995c6acb2704b3b9c21baba494ad726db"
        },
        "date": 1798614168213,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 8851391.2,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "1883014152dc800ddd2fa8495157e52af2c2d4f7",
          "message": "Merge pull request #949 from LoveDaisy/goal/wire-selected-lamp-mc-sky-preview-into-analyze\n\nWire selected Lamp MC sky preview into Analyze",
          "timestamp": "2026-12-30T17:27:40+08:00",
          "tree_id": "f727b190ea992f1e8c7442d27dc956d0ef5173f6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1883014152dc800ddd2fa8495157e52af2c2d4f7"
        },
        "date": 1798623117247,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 8163828,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "af6754bd8e9501e31619b1e7963e74088b82ba66",
          "message": "Merge pull request #950 from LoveDaisy/goal/add-implot-lamp-distance-profile-and-brushing-in\n\nAdd ImPlot Lamp distance profile and brushing in Inspector",
          "timestamp": "2026-12-30T19:04:16+08:00",
          "tree_id": "7b4185e929d9370ced5d36f53d95d8ce1958d30f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/af6754bd8e9501e31619b1e7963e74088b82ba66"
        },
        "date": 1798628848136,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 7959136.1,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "96402e69fb857ee156fff9b035a8fc95e79a9c08",
          "message": "Merge pull request #951 from LoveDaisy/goal/expose-lamp-distance-extent-and-256x128-sky-grid\n\nExpose Lamp distance extent and 256x128 sky grid",
          "timestamp": "2027-01-01T00:03:17+08:00",
          "tree_id": "a279c3a90bb4ad38b24bf80b5b44fe54e17c75b4",
          "url": "https://github.com/LoveDaisy/Lumice/commit/96402e69fb857ee156fff9b035a8fc95e79a9c08"
        },
        "date": 1798733242156,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 10941805.1,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "fd74d5e81ba921455cf26ae0512fb621ac986108",
          "message": "Merge pull request #952 from LoveDaisy/goal/align-lamp-inspector-ux-whole-sky-scope-adaptive\n\nAlign Lamp Inspector UX, Whole-Sky scope, adaptive bins, and smooth 256x128 preview",
          "timestamp": "2027-01-01T01:47:42+08:00",
          "tree_id": "bb6fd8aca8402fc1eda3f2dfe67b084b098bf0b3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/fd74d5e81ba921455cf26ae0512fb621ac986108"
        },
        "date": 1798739476018,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 6979388.7,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "87af459bcf243e132701d79593ef53a9d87adcb3",
          "message": "Merge pull request #953 from LoveDaisy/goal/keep-lamp-distance-profiles-independent-of-range\n\nKeep Lamp distance profiles independent of range filters",
          "timestamp": "2027-01-01T03:30:19+08:00",
          "tree_id": "b231cadeb51efda65006a32610f1389f5133a3da",
          "url": "https://github.com/LoveDaisy/Lumice/commit/87af459bcf243e132701d79593ef53a9d87adcb3"
        },
        "date": 1798745655943,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 7784062.9,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "a02fd98b36e47ebd64e2a08d94f64c0d27afaa4c",
          "message": "Merge pull request #958 from LoveDaisy/goal/stabilize-lamp-path-selection-and-clarify-outlin\n\nStabilize Lamp path selection and clarify outline legends",
          "timestamp": "2027-01-01T06:59:50+08:00",
          "tree_id": "73b9105d085d331dd6546ee4d75f38e41959b1cb",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a02fd98b36e47ebd64e2a08d94f64c0d27afaa4c"
        },
        "date": 1798758157278,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 10906403.2,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "6bae9a1732430b88fb5439a40aae33512de0fcf3",
          "message": "Merge pull request #959 from LoveDaisy/goal/extend-street-lamp-distance-controls-to-kilometr\n\nExtend street lamp distance controls to kilometre scales",
          "timestamp": "2027-01-01T07:33:43+08:00",
          "tree_id": "4d8b7dbd7baa148070a09de53dc431b6da67fd2f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6bae9a1732430b88fb5439a40aae33512de0fcf3"
        },
        "date": 1798760220710,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 7852670.8,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "27f32b19014497a68db03d74aefd45fc613e23e7",
          "message": "Merge pull request #960 from LoveDaisy/goal/keep-lamp-inspector-open-across-repeated-analysi\n\nKeep Lamp Inspector open across repeated analysis runs",
          "timestamp": "2027-01-01T08:20:30+08:00",
          "tree_id": "1e0674adf83f2ad1d969efcb6b221f5ae75947b8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/27f32b19014497a68db03d74aefd45fc613e23e7"
        },
        "date": 1798763007247,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 8501846.6,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "3695c7bcc2b2d080f895c4f60ccd7dbb80632512",
          "message": "Merge pull request #961 from LoveDaisy/goal/document-gui-automation-input-troubleshooting\n\nDocument GUI automation input troubleshooting",
          "timestamp": "2027-01-01T09:17:19+08:00",
          "tree_id": "5ff2150ceba55b9d0419e53449ed0b1c0e6a8f44",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3695c7bcc2b2d080f895c4f60ccd7dbb80632512"
        },
        "date": 1798766399195,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 9125347,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "00dd2eeb6d3e21392b07644816e18a90d253a6da",
          "message": "Merge pull request #962 from LoveDaisy/goal/prevent-gui-startup-from-clobbering-user-logs\n\nPrevent GUI startup from clobbering user logs",
          "timestamp": "2027-01-01T10:09:52+08:00",
          "tree_id": "8215446370a0ba2b99fb94cd50612869478c113d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/00dd2eeb6d3e21392b07644816e18a90d253a6da"
        },
        "date": 1798769581290,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 9030268.8,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "378bf5734431c918df54533f43edf9e2186c8fc6",
          "message": "Merge pull request #963 from LoveDaisy/goal/enable-direct-distance-sweeping-with-comparable\n\nEnable direct distance sweeping with comparable Lamp heatmaps",
          "timestamp": "2027-01-01T10:31:08+08:00",
          "tree_id": "c9a207e15ed15d6cb22ecea6fe121a4d4d323ef9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/378bf5734431c918df54533f43edf9e2186c8fc6"
        },
        "date": 1798770853262,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 7989195.5,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "51b488a7c870a402a2a116f7b2cce88f42312d2b",
          "message": "Merge pull request #964 from LoveDaisy/goal/bound-lamp-path-analysis-and-correct-random-orie\n\nBound Lamp path analysis and correct Random orientation handling",
          "timestamp": "2027-01-01T14:43:57+08:00",
          "tree_id": "f9f342576620d9aced16da13a52fe7b8e857e847",
          "url": "https://github.com/LoveDaisy/Lumice/commit/51b488a7c870a402a2a116f7b2cce88f42312d2b"
        },
        "date": 1798786087583,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 8325039,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "eee4bce77dd6f34758e7bc6b5176999ce933e793",
          "message": "Merge pull request #965 from LoveDaisy/goal/preserve-lamp-inspection-and-uninterrupted-roi-g\n\nPreserve Lamp inspection and ROI gesture ownership across changes",
          "timestamp": "2027-01-01T15:27:29+08:00",
          "tree_id": "ccc04a04ba809f70a8e0d1ccdba54da1789bb8a5",
          "url": "https://github.com/LoveDaisy/Lumice/commit/eee4bce77dd6f34758e7bc6b5176999ce933e793"
        },
        "date": 1798788638491,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 8932293.5,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "204afe6360efcfbef60ae8676918d0dbd145d893",
          "message": "Merge pull request #966 from LoveDaisy/goal/distinguish-lamp-distance-selections-and-simplif\n\nClarify Lamp distance selections and simplify uncertainty display",
          "timestamp": "2027-01-01T16:01:50+08:00",
          "tree_id": "22c11e0c70933c5d1df320062f9cdff70cee352a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/204afe6360efcfbef60ae8676918d0dbd145d893"
        },
        "date": 1798790694471,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 10090548.5,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "0d159632814bb33ffc052703a795da05884015e8",
          "message": "Merge pull request #968 from LoveDaisy/goal/clarify-kilometre-scale-lamp-geometry-and-beam-i\n\nClarify kilometre-scale lamp geometry and beam illustrations",
          "timestamp": "2027-01-01T16:58:55+08:00",
          "tree_id": "be2a064b0cf2e6fcb829edd22f53de13f19c2052",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0d159632814bb33ffc052703a795da05884015e8"
        },
        "date": 1798794235276,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 10044289.6,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "20f0fbff551a67b7dce4ee6721234ded7bca0928",
          "message": "Merge pull request #967 from LoveDaisy/goal/keep-lamp-sky-visible-and-clarify-analysis-statu\n\nKeep Lamp sky visible and clarify analysis status",
          "timestamp": "2027-01-01T17:52:44+08:00",
          "tree_id": "ff3b7c2f0ce704cc1a1aa360d604c894c03ad32c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/20f0fbff551a67b7dce4ee6721234ded7bca0928"
        },
        "date": 1798797353420,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 8944414.8,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "d54e894e5476ffac6de21868eb195ebeab6695df",
          "message": "Merge pull request #969 from LoveDaisy/goal/add-render-rays-clean-examples-and-bundle-into-r\n\nAdd render --rays, clean examples, and bundle into releases",
          "timestamp": "2027-01-02T03:09:10+08:00",
          "tree_id": "f10b055eae11a3ac01d35296810268ec4052a913",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d54e894e5476ffac6de21868eb195ebeab6695df"
        },
        "date": 1798830745415,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 10100683.8,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "8eea5918fe9ffec6e3fb0425536021b01eced6a5",
          "message": "Merge pull request #970 from LoveDaisy/goal/overhaul-user-manual-prebuilt-path-concepts-and\n\nOverhaul user manual: prebuilt path, concepts, and Recipe 3",
          "timestamp": "2027-01-02T03:40:57+08:00",
          "tree_id": "27d037fe1f93995d81736858ac2e87a45539a9da",
          "url": "https://github.com/LoveDaisy/Lumice/commit/8eea5918fe9ffec6e3fb0425536021b01eced6a5"
        },
        "date": 1798832654508,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 10676746.5,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "b379cf54e138b7ee1cae38a5aa08a01ddb3102a0",
          "message": "Merge pull request #971 from LoveDaisy/goal/add-3d-spatial-density-and-box-brushing-to-lamp\n\nAdd 3D spatial density and box brushing to Lamp Inspector",
          "timestamp": "2027-01-02T03:55:34+08:00",
          "tree_id": "8094f87c5780a7bcdc0f7673d9202386d8b005b1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b379cf54e138b7ee1cae38a5aa08a01ddb3102a0"
        },
        "date": 1798833520434,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 10476352.5,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "42fd55bf8781e13ceb84277a9ab55aa006fc5e47",
          "message": "Merge pull request #972 from LoveDaisy/goal/add-lamp-sample-picking-and-3d-crystal-inspectio\n\nAdd Lamp sample picking and 3D crystal inspection",
          "timestamp": "2027-01-02T05:05:17+08:00",
          "tree_id": "7d81146c2b783a48e76dd6bc273978cd4c92536e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/42fd55bf8781e13ceb84277a9ab55aa006fc5e47"
        },
        "date": 1798837795826,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 10104259.4,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "44610de65f5f019bb62dd4899e39a3a5e39ac272",
          "message": "Merge pull request #973 from LoveDaisy/goal/fix-lamp-eye-view-projection-sign-and-bare-imgui\n\nFix Lamp Eye-view projection sign and bare-ImGui binary diff crash",
          "timestamp": "2027-01-02T06:08:16+08:00",
          "tree_id": "64dc1f75659aa80e06cf1a0aa82e5d3be8888e0a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/44610de65f5f019bb62dd4899e39a3a5e39ac272"
        },
        "date": 1798841540129,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 8207107.7,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "1544b4a4d04859a56949e1a84cb2b94a999cf682",
          "message": "Merge pull request #974 from LoveDaisy/goal/rewrite-analyze-manual-ch-06-and-regenerate-all\n\ndocs: rewrite Analyze manual ch.06 and regenerate v5.3.0 figures",
          "timestamp": "2027-01-02T08:37:07+08:00",
          "tree_id": "17cf11ab37103d11602c74b40ecac22d55576fed",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1544b4a4d04859a56949e1a84cb2b94a999cf682"
        },
        "date": 1798850433099,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 7367363.9,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "9f39ce10612bc82d484b99ca8ad427eaa5e177d7",
          "message": "Merge pull request #975 from LoveDaisy/goal/polish-lamp-inspector-layout-sample-pane-and-out\n\nPolish Lamp Inspector layout, sample pane, and outline clarity",
          "timestamp": "2027-01-02T10:02:40+08:00",
          "tree_id": "25aac72e1961fbf66b52349585551112d2e9a198",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9f39ce10612bc82d484b99ca8ad427eaa5e177d7"
        },
        "date": 1798855575436,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 9633602.8,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "54ab2a073bd505191dd3637cb909ae823b21e37a",
          "message": "Merge pull request #976 from LoveDaisy/goal/fix-3d-density-orbit-drag-direction-and-unify-in\n\nFix 3D Density orbit drag direction and unify Inspector default size",
          "timestamp": "2027-01-02T11:44:13+08:00",
          "tree_id": "51676017687ebc9b42f66d211abd1b9f23757327",
          "url": "https://github.com/LoveDaisy/Lumice/commit/54ab2a073bd505191dd3637cb909ae823b21e37a"
        },
        "date": 1798861646775,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 8361013.3,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "8211e487c24a47ecbdf22de0e71905fb9fe33a0f",
          "message": "Merge pull request #977 from LoveDaisy/goal/refresh-five-lamp-analyze-documentation-figures\n\ndocs: refresh five Lamp Analyze figures for polished UI",
          "timestamp": "2027-01-02T12:14:49+08:00",
          "tree_id": "23e3ff2a7f94b354dfba5922843f6e08d858382a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/8211e487c24a47ecbdf22de0e71905fb9fe33a0f"
        },
        "date": 1798863489466,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 7305480.4,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "75882e67c90ae9ac852d6ef162abf0600850cf05",
          "message": "Merge pull request #978 from LoveDaisy/goal/cut-release-5-3-0\n\nCut release 5.3.0",
          "timestamp": "2027-01-02T12:33:35+08:00",
          "tree_id": "371607d11950196a1e271804b67aeadc4a367eec",
          "url": "https://github.com/LoveDaisy/Lumice/commit/75882e67c90ae9ac852d6ef162abf0600850cf05"
        },
        "date": 1798864673616,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 7465063.2,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "15fd6762b658d91207b2048c8b8756449eb6bb99",
          "message": "Merge pull request #979 from LoveDaisy/goal/allow-bundled-examples-and-quickstart-in-windows\n\nAllow bundled examples and QUICKSTART in Windows package check",
          "timestamp": "2027-01-02T13:14:58+08:00",
          "tree_id": "87996bc60843209ca5b140a18fb2e6f5a77375ae",
          "url": "https://github.com/LoveDaisy/Lumice/commit/15fd6762b658d91207b2048c8b8756449eb6bb99"
        },
        "date": 1798867071942,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 8115828.2,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "97956004f12baaf26f60a798ea638246989a551e",
          "message": "Merge pull request #981 from LoveDaisy/goal/prune-obsolete-scripts-unasserted-gui-captures-a\n\nPrune obsolete scripts, unasserted GUI captures, and add anti-bloat rules",
          "timestamp": "2027-01-02T17:30:54+08:00",
          "tree_id": "cdc587a9a55ba30551b9a97d5bc2732736060c62",
          "url": "https://github.com/LoveDaisy/Lumice/commit/97956004f12baaf26f60a798ea638246989a551e"
        },
        "date": 1798882431638,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 9085461.7,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "3bf12bcf482c12f19a598478720fc36af6caceb8",
          "message": "Merge pull request #980 from LoveDaisy/goal/remove-dead-core-code-and-share-filter-shared-h\n\nRemove dead core code and share filter_shared.h in MSL",
          "timestamp": "2027-01-02T17:57:43+08:00",
          "tree_id": "cd8bd10567b5380b2abf091ab8ba546e216b9806",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3bf12bcf482c12f19a598478720fc36af6caceb8"
        },
        "date": 1798884467972,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 9480046.2,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      },
      {
        "commit": {
          "author": {
            "email": "zhangjiajie043@gmail.com",
            "name": "Jiajie Zhang",
            "username": "LoveDaisy"
          },
          "committer": {
            "email": "noreply@github.com",
            "name": "GitHub",
            "username": "web-flow"
          },
          "distinct": true,
          "id": "e83a3486186f30d13c0cd083d437654c3d869b25",
          "message": "Merge pull request #982 from LoveDaisy/goal/consolidate-lumice-scene-c-abi-onto-canonical-co\n\nConsolidate LUMICE_Scene C ABI onto canonical Core JSON",
          "timestamp": "2027-01-02T18:33:17+08:00",
          "tree_id": "df8e8f8b34d04d938a5de2c11c2e86121947f697",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e83a3486186f30d13c0cd083d437654c3d869b25"
        },
        "date": 1798886229702,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 9238049.6,
            "unit": "rays/sec",
            "extra": "Metal; bench_config; 10 drain windows"
          }
        ]
      }
    ]
  }
}