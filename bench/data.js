window.BENCHMARK_DATA = {
  "lastUpdate": 1796914776710,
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
          "id": "ab73dccde5f9f36162d9599e10b674ec95e2a17a",
          "message": "Merge pull request #653 from LoveDaisy/feat/policy-gate-timebomb-fixture\n\ntest(scripts): decouple tracker policy-gate fixtures from the wall clock",
          "timestamp": "2026-11-26T03:04:35+08:00",
          "tree_id": "4a8e9b71faed5f6dd968776cdd6079439ec02f62",
          "url": "https://github.com/LoveDaisy/Lumice/commit/ab73dccde5f9f36162d9599e10b674ec95e2a17a"
        },
        "date": 1795634550395,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 336835.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 504959.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 426341.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 301324.3,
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
          "id": "846c30008635ac506d0664114c44b96142b87da4",
          "message": "Merge pull request #651 from LoveDaisy/feat/caustic-marker-declutter\n\nfix(analyze-map): declutter caustic markers with own layer group and pile aggregation",
          "timestamp": "2026-11-26T03:35:17+08:00",
          "tree_id": "d7afd09f3cd1e70dcff66b286135f5160cf3c1c4",
          "url": "https://github.com/LoveDaisy/Lumice/commit/846c30008635ac506d0664114c44b96142b87da4"
        },
        "date": 1795636851550,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 421005,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 505635.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 389696.8,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 465806.5,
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
          "id": "2075f95b8a98f5716d7e6792cb070ecfae282307",
          "message": "Merge pull request #655 from LoveDaisy/feat/raypath-layers-ui\n\nfeat(analyze-map): themed table replaces the bare layer switches",
          "timestamp": "2026-11-26T07:44:03+08:00",
          "tree_id": "c35f36bd1be756dc2a2d06b06323bb86c8b3c330",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2075f95b8a98f5716d7e6792cb070ecfae282307"
        },
        "date": 1795650915493,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 406375.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 506946.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 457510,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 363813.2,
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
          "id": "b8fe6c8550932e7aff53ee851f4ba48b9ed93f40",
          "message": "Merge pull request #652 from LoveDaisy/feat/rho-deep-tail-curve\n\nfix(gui): rho curve reads log densities on an independent axis; adopt the interpretive branch",
          "timestamp": "2026-11-26T09:02:03+08:00",
          "tree_id": "22ed15e99f07f7620cb8b9a1a189970bf09e1edf",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b8fe6c8550932e7aff53ee851f4ba48b9ed93f40"
        },
        "date": 1795656440597,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 287968.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 506414.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 525010.4,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 513020.3,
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
          "id": "6f2d696ad1743bef647f6647b1b87f3bdb7e276d",
          "message": "Merge pull request #658 from LoveDaisy/feat/parry-survey-nonterminal-hang\n\ntest(gui): single-source the survey partial-budget note (Parry survey hang verdict)",
          "timestamp": "2026-11-26T17:24:07+08:00",
          "tree_id": "5db2995bb95caa5a58cf49210337423e630afc4d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6f2d696ad1743bef647f6647b1b87f3bdb7e276d"
        },
        "date": 1795686113167,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 273754.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 505796.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 411700.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 360337.5,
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
          "id": "ade1b7284b5b65885cc0128475b9945a45d1cf42",
          "message": "Merge pull request #659 from LoveDaisy/feat/arc-recovery-engine\n\nfeat: ordered fold-arc recovery — the caustic cards become drawable, pickable arcs",
          "timestamp": "2026-11-26T23:28:25+08:00",
          "tree_id": "256b9d8575ae467edf24be35717238970dfd46e2",
          "url": "https://github.com/LoveDaisy/Lumice/commit/ade1b7284b5b65885cc0128475b9945a45d1cf42"
        },
        "date": 1795708848281,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 351922.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 504262.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 530511.3,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 365946.1,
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
          "id": "69d5e0e8d16b6a7134876bbf120530716abe9acc",
          "message": "Merge pull request #660 from LoveDaisy/goal/add-2d-j-0-caustic-continuation-and-posecurve-in\n\nfeat(analytic): add 2D J=0 caustic continuation and unified PoseCurve",
          "timestamp": "2026-11-27T20:18:13+08:00",
          "tree_id": "92cce1de4d6d2d6168871034b0d63f748257f900",
          "url": "https://github.com/LoveDaisy/Lumice/commit/69d5e0e8d16b6a7134876bbf120530716abe9acc"
        },
        "date": 1795782963928,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 338719.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 502350.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 516676.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 310139.6,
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
          "id": "db80d09847e73993c42c92dd86a70188c8154bf8",
          "message": "Merge pull request #661 from LoveDaisy/goal/refactor-caustic-continuation-to-o-1-residual-co\n\nrefactor(analytic): switch caustic continuation to O(1) J_reg contract and split modules",
          "timestamp": "2026-11-28T02:30:54+08:00",
          "tree_id": "7d2b9b61cdb956630a349cb546570bdbeeea9683",
          "url": "https://github.com/LoveDaisy/Lumice/commit/db80d09847e73993c42c92dd86a70188c8154bf8"
        },
        "date": 1795805357551,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 303723.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 504326.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 531842.2,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 311891,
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
          "id": "6d2a8a79915f62a319ee93debc11f4f69a027dc5",
          "message": "Merge pull request #663 from LoveDaisy/chore/duration-budget-unblock\n\nRaise ctest phase budgets: macOS 560->660, Ubuntu x86_64 360->420 (transitional)",
          "timestamp": "2026-11-28T12:43:40+08:00",
          "tree_id": "0b672b4dc85982dc426c9700348a861ed3cb42c9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6d2a8a79915f62a319ee93debc11f4f69a027dc5"
        },
        "date": 1795842337135,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 410656.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 503933.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 525473.2,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 329193.8,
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
          "id": "f6818f15b3c4692f2442f1cc67388528deb0556a",
          "message": "Merge pull request #662 from LoveDaisy/goal/add-pathintrinsic-cached-per-path-intrinsic-obje\n\nAdd PathIntrinsic: cached per-path intrinsic object over verified analytic assets",
          "timestamp": "2026-11-28T13:10:01+08:00",
          "tree_id": "3f13d52cd70cf6532691fe2533e37147bd73f5bb",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f6818f15b3c4692f2442f1cc67388528deb0556a"
        },
        "date": 1795843708963,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 329446.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 506139.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 422982.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 311135.6,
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
          "id": "45ae9033274b82965bdb6ce727f413a1ee80ac2d",
          "message": "Merge pull request #664 from LoveDaisy/goal/add-axisposedensity-exact-pose-density-for-all-a\n\nAdd AxisPoseDensity: exact pose density for all AxisDistribution types",
          "timestamp": "2026-11-28T13:44:48+08:00",
          "tree_id": "87de178a912fdc0dea12eaf3ddc139b17c8b8606",
          "url": "https://github.com/LoveDaisy/Lumice/commit/45ae9033274b82965bdb6ce727f413a1ee80ac2d"
        },
        "date": 1795845378235,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 287598.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 505617.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 364297.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 371250.8,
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
          "id": "7522f1f29792ff614c719977648b7540d06fe56d",
          "message": "Merge pull request #665 from LoveDaisy/goal/add-skyblurfield-pose-covariance-pushforward-bri\n\nAdd SkyBlurField: pose-covariance pushforward bridging distribution and skeleton",
          "timestamp": "2026-11-28T14:59:02+08:00",
          "tree_id": "e0da2beaa3fd78cd6344e699f682e3c8f854163f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/7522f1f29792ff614c719977648b7540d06fe56d"
        },
        "date": 1795850385284,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 318795.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 506929,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 529632.9,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 312563.3,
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
          "id": "f887f0b8e61374964089b72fcd59f1fefebbf864",
          "message": "Merge pull request #666 from LoveDaisy/goal/add-curveprofile-per-node-physical-profile-with\n\nAdd CurveProfile: per-node physical profile with multi-lambda TIR along PoseCurve",
          "timestamp": "2026-11-28T16:08:37+08:00",
          "tree_id": "23bdb5dbe2778cba8771517b6bb25802b5f446ee",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f887f0b8e61374964089b72fcd59f1fefebbf864"
        },
        "date": 1795854305185,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 334046.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 503143.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 523297.7,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 370541.5,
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
          "id": "20e10457911e2268e8dd848f21ea0b623505d2af",
          "message": "Merge pull request #667 from LoveDaisy/goal/analyze\n\n按审计清单整体退役旧 analyze 栈测试",
          "timestamp": "2026-11-28T23:51:10+08:00",
          "tree_id": "5e7e7d826074b3dd37f4d865b750ef2bcd8d1e62",
          "url": "https://github.com/LoveDaisy/Lumice/commit/20e10457911e2268e8dd848f21ea0b623505d2af"
        },
        "date": 1795881507996,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 348059.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 505630,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 529093.5,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 494666.7,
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
          "id": "70dda9574544802c694f797db371a6c915332fce",
          "message": "Merge pull request #668 from LoveDaisy/goal/analyze-v2-goal-3a-c\n\nAnalyze v2 Goal 3a：四对象新 C 能力面",
          "timestamp": "2026-11-29T10:41:00+08:00",
          "tree_id": "209c9c5ddbbea7e7ae1370ae142bbee7e501b2c8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/70dda9574544802c694f797db371a6c915332fce"
        },
        "date": 1795920516637,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 321321.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 505042.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 423471,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 372331.3,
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
          "id": "def32ad4fe97ac4e391acf8b85ccc993bd4f6858",
          "message": "Merge pull request #669 from LoveDaisy/goal/build-test-build-sh-t-test-sh\n\n重构 build/test 脚本边界：build.sh 去 -t，测试权归 test.sh",
          "timestamp": "2026-11-29T13:08:46+08:00",
          "tree_id": "06650fc4f0f14b809043e9e94b9076816887402a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/def32ad4fe97ac4e391acf8b85ccc993bd4f6858"
        },
        "date": 1795929362328,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 303490.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 538993,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 527932.3,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 368617.5,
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
          "id": "5e83f5818db40c60a6b4320b9317ea3a6c418c0e",
          "message": "Merge pull request #670 from LoveDaisy/goal/analyze-v2-goal-3b-1-imgui-viewmodel\n\nfeat(analyze): framework-free presenter core (Goal 3b-1)",
          "timestamp": "2026-11-29T13:50:37+08:00",
          "tree_id": "fc0eefbae5cbad0784ab6a1ded4cc855ce0d0097",
          "url": "https://github.com/LoveDaisy/Lumice/commit/5e83f5818db40c60a6b4320b9317ea3a6c418c0e"
        },
        "date": 1795931862941,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 414844.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 503671.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 426859.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 374034.8,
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
          "id": "f21dee986b67c1e62b74f93eeaacdadbd4be600b",
          "message": "Merge pull request #671 from LoveDaisy/goal/make-retained-frame-preview-texture-test-determi-608e020e\n\nMake retained-frame preview texture test deterministic",
          "timestamp": "2026-11-29T15:24:42+08:00",
          "tree_id": "3126652cfccde5ca492014fb7159f170e22108e3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f21dee986b67c1e62b74f93eeaacdadbd4be600b"
        },
        "date": 1795937753404,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 275724.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 504730,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 367112,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 312207.3,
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
          "id": "d2375a3b3d8602ef36671b2f896f9d7b22aa0be9",
          "message": "Merge pull request #672 from LoveDaisy/goal/load-aware-quick-gate-with-mechanical-inconclusi\n\nLoad-aware quick gate with mechanical inconclusive rule",
          "timestamp": "2026-11-29T22:52:41+08:00",
          "tree_id": "58d38b2561d2f642ce34022165be61545e6e78f7",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d2375a3b3d8602ef36671b2f896f9d7b22aa0be9"
        },
        "date": 1795964368661,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 338655.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 539008.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 526126.8,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 339179.1,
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
          "id": "e94f682836edda782e084c8fb392a98336eeedea",
          "message": "Merge pull request #673 from LoveDaisy/goal/correctness-pool-determinization-semantic-audit\n\nCorrectness-pool determinization: semantic audit then per-class fix",
          "timestamp": "2026-11-30T05:04:08+08:00",
          "tree_id": "919246ba6d2ccbbda83b3ccfc09225d55a56b2fe",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e94f682836edda782e084c8fb392a98336eeedea"
        },
        "date": 1795987164760,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 316252.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 505338.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 533293.3,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 331032.9,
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
          "id": "3045e0903c9e417b0783698ebbee4cb8905e5bf5",
          "message": "Merge pull request #674 from LoveDaisy/goal/gui-spec\n\ndocs(gui): shared GUI controls design and bare-ImGui adoption spec",
          "timestamp": "2026-11-30T15:01:34+08:00",
          "tree_id": "0ba9db2ee579c181c0e43a4f13928e6cb19aea0c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3045e0903c9e417b0783698ebbee4cb8905e5bf5"
        },
        "date": 1796022547961,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 294687.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 503702.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 359727.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 314971.4,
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
          "id": "193533a3b638d3ad08a2bdb37c6c8ad74546ad9c",
          "message": "Merge pull request #675 from LoveDaisy/goal/analyze-v2-3b-2-d-p-presenter\n\nAnalyze v2 3b-2：D_P 临界点地形 + presenter 六项能力义务",
          "timestamp": "2026-11-30T16:27:54+08:00",
          "tree_id": "ac85c6e2b76266c99a9e5f9318c6426ef0b7fc00",
          "url": "https://github.com/LoveDaisy/Lumice/commit/193533a3b638d3ad08a2bdb37c6c8ad74546ad9c"
        },
        "date": 1796027745834,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 367985.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 504876.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 531072.9,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 312948.3,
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
          "id": "004d7691417a1fd31efd4314a9b8cd08b89da543",
          "message": "Merge pull request #680 from LoveDaisy/goal/analyze-v2-3c-1-bandsum-v2-axisposedensity-analy\n\nAnalyze v2 3c-1:BandSum 接入 v2 AxisPoseDensity(analytic 适配 + lumice_analyze.h C 面 + presenter 薄封装)",
          "timestamp": "2026-12-01T23:12:15+08:00",
          "tree_id": "c5531026216664cd9370c75816f64afbca9891c6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/004d7691417a1fd31efd4314a9b8cd08b89da543"
        },
        "date": 1796138460357,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 281264.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 507023.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 530881.3,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 333016.2,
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
          "id": "7f5aaff5408ebd5454815117dba80082a963f391",
          "message": "Merge pull request #681 from LoveDaisy/goal/analyze-v2-3c-2-gui-imgui-analyze\n\nfeat(gui): add shared interaction components and bare-ImGui gate",
          "timestamp": "2026-12-02T03:08:23+08:00",
          "tree_id": "016a0e08731dac3739fe9e968059e4518f6caf87",
          "url": "https://github.com/LoveDaisy/Lumice/commit/7f5aaff5408ebd5454815117dba80082a963f391"
        },
        "date": 1796152702299,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 330846.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 507313.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 531440.3,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 304517.7,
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
          "id": "4d7da5945d11869c3fbcb46e290a226924d54d69",
          "message": "Merge pull request #682 from LoveDaisy/goal/analyze-v2-3c-3-path-inspector-analyzeruntime-wi\n\nAnalyze v2 3c-3:Path Inspector 纯增量(AnalyzeRuntime + 首波四无状态视图 + Wide/Compact 双布局)",
          "timestamp": "2026-12-02T07:08:37+08:00",
          "tree_id": "9c178b7688cb4ecc50630c1bffecae0ee7fc1986",
          "url": "https://github.com/LoveDaisy/Lumice/commit/4d7da5945d11869c3fbcb46e290a226924d54d69"
        },
        "date": 1796167121130,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 333006.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 506039.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 525271.8,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 311071.7,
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
          "id": "c1453022b574e8089c05a0be9ebcb799e91d5c47",
          "message": "Merge pull request #683 from LoveDaisy/goal/quick\n\nquick 闸零等窗:正确性层移除负载窗口机制",
          "timestamp": "2026-12-02T08:18:22+08:00",
          "tree_id": "3112dbba6c67862e74c85f233adf261eff0e3452",
          "url": "https://github.com/LoveDaisy/Lumice/commit/c1453022b574e8089c05a0be9ebcb799e91d5c47"
        },
        "date": 1796171170382,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 307059.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 505717.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 533764,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 335799.4,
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
          "id": "fe8bb619a75178eb9d4a8cfc8d836c3dca6f06a7",
          "message": "Merge pull request #684 from LoveDaisy/goal/port-locked-e2e-python-environment-to-main\n\nPort locked e2e Python environment to main",
          "timestamp": "2026-12-02T09:12:42+08:00",
          "tree_id": "264d02cdf265e34b635d7eba2b801a64f5ab5783",
          "url": "https://github.com/LoveDaisy/Lumice/commit/fe8bb619a75178eb9d4a8cfc8d836c3dca6f06a7"
        },
        "date": 1796174451706,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 333899.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 506257.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 532405.2,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 325424.9,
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
          "id": "9345c55f068a5c490b07356c211fbe1789f6446f",
          "message": "Merge pull request #685 from LoveDaisy/goal/quick-closing-build-gui-ci-gui\n\ntest: close locally with a complete parallel GUI pool",
          "timestamp": "2026-12-02T10:06:25+08:00",
          "tree_id": "04c64e9639024205cf619a6dde9e2946c38dd743",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9345c55f068a5c490b07356c211fbe1789f6446f"
        },
        "date": 1796177642690,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 415972,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 505066.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 423829.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 310691.9,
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
          "id": "9a79855655770e6122de25e61bcf5ff0086a27a0",
          "message": "Merge pull request #686 from LoveDaisy/goal/analyze-v2-3c-4-analyze-gui-23k\n\nfeat(analyze): switch workspace to v2 base and retire the old Analyze GUI",
          "timestamp": "2026-12-02T12:04:14+08:00",
          "tree_id": "03adbac0c1cdf7466d2b11b00eda4d9b56ab9390",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9a79855655770e6122de25e61bcf5ff0086a27a0"
        },
        "date": 1796185205860,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 267692.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 505646.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 525247.4,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 479068.4,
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
          "id": "94303ce87b9b78f9a2c39aedab15fb1919a481e5",
          "message": "Merge pull request #687 from LoveDaisy/goal/harden-test-environment-spaced-paths-cmake-pytes\n\nHarden test environment: spaced paths, CMake pytest, composite OOM",
          "timestamp": "2026-12-02T15:37:37+08:00",
          "tree_id": "f65633a6e86f191179a6d5f247603cdf292b9dca",
          "url": "https://github.com/LoveDaisy/Lumice/commit/94303ce87b9b78f9a2c39aedab15fb1919a481e5"
        },
        "date": 1796197461236,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 264305.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 505648.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 525586.3,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 309673.6,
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
          "id": "5baf4646d69c0bfe0f5295e874466992ede84560",
          "message": "Merge pull request #688 from LoveDaisy/goal/retire-legacy-raypath-stack-c-api-cli-and-obsole\n\nRetire legacy raypath stack, C API, CLI, and obsolete tests",
          "timestamp": "2026-12-02T18:38:33+08:00",
          "tree_id": "b4350b294f079fb6efa5900c70570b730e895609",
          "url": "https://github.com/LoveDaisy/Lumice/commit/5baf4646d69c0bfe0f5295e874466992ede84560"
        },
        "date": 1796208838002,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 381534.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 508810.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 532581.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 364556.6,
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
          "id": "499b5d08ccbc4981fe24a5abc7d727675814b41c",
          "message": "Merge pull request #689 from LoveDaisy/goal/restore-analyze-3-column-layout-main-camera-gest\n\nRestore Analyze 3-column layout, main camera gestures, and shared 3D orbit",
          "timestamp": "2026-12-03T00:02:19+08:00",
          "tree_id": "cc4bef361d52016146cec455662926ddc1b1322e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/499b5d08ccbc4981fe24a5abc7d727675814b41c"
        },
        "date": 1796228029302,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 289866.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 507362.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 559888,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 309931.1,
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
          "id": "515c7a70cae633f099a6ecc442bf68dd681cb2fb",
          "message": "Merge pull request #690 from LoveDaisy/goal/fuse-analyze-sky-map-into-main-picture-with-asyn\n\nFuse Analyze Sky Map into main picture with async cache",
          "timestamp": "2026-12-03T03:12:17+08:00",
          "tree_id": "e474bbf0464ac5b44c9a3261e2cc73fcdef47330",
          "url": "https://github.com/LoveDaisy/Lumice/commit/515c7a70cae633f099a6ecc442bf68dd681cb2fb"
        },
        "date": 1796239512999,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 450447.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 506796.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 398290.4,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 507002,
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
          "id": "b550e4ad4f4280c9efd14443f1b27c2a15af60ef",
          "message": "Merge pull request #695 from LoveDaisy/goal/redesign-path-inspector-with-red-layout-1d-curve\n\nRedesign Path Inspector with red layout, 1D curve, and 3D crystal frames",
          "timestamp": "2026-12-03T04:14:10+08:00",
          "tree_id": "055aa3d180a526bf55daac41a4bb52e15a2ee4a6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b550e4ad4f4280c9efd14443f1b27c2a15af60ef"
        },
        "date": 1796242882153,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 383148.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 507369.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 533688.9,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 304870.9,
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
          "id": "e4efb2f0d19d1c9c17723947960b0be385b58805",
          "message": "Merge pull request #696 from LoveDaisy/goal/implement-interactive-3d-u-sphere-globe-in-path\n\nImplement interactive 3D u-Sphere Globe in Path Inspector",
          "timestamp": "2026-12-03T05:02:37+08:00",
          "tree_id": "45a1bd33391eeba6852e15bcfe3e5af4abcc003a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e4efb2f0d19d1c9c17723947960b0be385b58805"
        },
        "date": 1796246062598,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 333368.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 506565,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 367188.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 484964.7,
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
          "id": "f2b546988b767b2a6739333f328d26dc27fd2ca1",
          "message": "Merge pull request #697 from LoveDaisy/goal/fix-analyze-direction-signs-and-wire-p-b-d-symme\n\nFix Analyze direction signs and wire P/B/D symmetry expansion",
          "timestamp": "2026-12-03T12:40:14+08:00",
          "tree_id": "34c61bbd9f149c8bc62b408bf017698f9c25ddb5",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f2b546988b767b2a6739333f328d26dc27fd2ca1"
        },
        "date": 1796273627898,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 330506.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 506012.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 368407.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 354489.9,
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
          "id": "8dd5f3872ac538f33e0baaf999137ade2fa926ab",
          "message": "Merge pull request #699 from LoveDaisy/goal/unify-render-analyze-3-column-shell-and-polish-a\n\nUnify Render/Analyze 3-column shell and polish Analyze main workspace",
          "timestamp": "2026-12-03T13:57:11+08:00",
          "tree_id": "a390e318fcc32a7814b165ca80975bccbe566904",
          "url": "https://github.com/LoveDaisy/Lumice/commit/8dd5f3872ac538f33e0baaf999137ade2fa926ab"
        },
        "date": 1796277984798,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 316981.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 508065,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 574770.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 311331.3,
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
          "id": "391efd0ef052efe39fe5afe7b514131aea69d726",
          "message": "Merge pull request #701 from LoveDaisy/goal/polish-path-inspector-views-vertical-rho-legend\n\nPolish Path Inspector views: vertical rho legend, X-Ray crystal, u-Sphere overlays",
          "timestamp": "2026-12-03T15:28:29+08:00",
          "tree_id": "81dd2099880bf916f4431b5e57193e3221e0abd9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/391efd0ef052efe39fe5afe7b514131aea69d726"
        },
        "date": 1796283867343,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 297938.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 507452.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 530087.9,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 308355.9,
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
          "id": "85180b682413229b5c8cfbc3c133573f0f948427",
          "message": "Merge pull request #702 from LoveDaisy/goal/upgrade-bandsum-to-dual-fisheye-grid-smooth-deco\n\nUpgrade BandSum to dual-fisheye grid, smooth decoupled bandwidth, and CPU multithreading",
          "timestamp": "2026-12-03T22:34:54+08:00",
          "tree_id": "db0597bc08cae43761940fa7290e4bff7ca976f0",
          "url": "https://github.com/LoveDaisy/Lumice/commit/85180b682413229b5c8cfbc3c133573f0f948427"
        },
        "date": 1796309380044,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 378696.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 507443.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 554102.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 285215.1,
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
          "id": "4042a92e03f0ebc831654d2a1f6b3ad00295c614",
          "message": "Merge pull request #703 from LoveDaisy/goal/redesign-analyze-main-workspace-flow-unified-can\n\nRedesign Analyze main workspace flow, unified canvas layers, and visualization palette",
          "timestamp": "2026-12-03T23:57:24+08:00",
          "tree_id": "f6b185e1e4f12b087eba7926f4274df775de32f3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/4042a92e03f0ebc831654d2a1f6b3ad00295c614"
        },
        "date": 1796314429185,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 329381.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 506113.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 530900.3,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 316861.7,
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
          "id": "947e728042884c101e483edb560791062d714f7f",
          "message": "Merge pull request #704 from LoveDaisy/goal/redesign-path-inspector-arc-fiber-context-flow-a\n\nRedesign Path Inspector Arc/Fiber context flow and polish 3D Crystal and u-Sphere panes",
          "timestamp": "2026-12-04T01:26:28+08:00",
          "tree_id": "1bf5383fa8abf59b6b0aeb3db69b15d034d62309",
          "url": "https://github.com/LoveDaisy/Lumice/commit/947e728042884c101e483edb560791062d714f7f"
        },
        "date": 1796319738125,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 314921.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 507446.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 416776.5,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 309697.6,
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
          "id": "b830a768b5b70951476d63306263a2fcaeb99293",
          "message": "Merge pull request #705 from LoveDaisy/goal/smooth-collapsed-rank-1-fiber-tracking-in-causti\n\nSmooth collapsed rank-1 fiber tracking in caustic continuation (eliminate 3-1-6 jagged artifacts)",
          "timestamp": "2026-12-04T03:19:35+08:00",
          "tree_id": "029295a197a66e2cbd18ab2c15ce02b5f011e72e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b830a768b5b70951476d63306263a2fcaeb99293"
        },
        "date": 1796326168987,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 380686.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 506785.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 532767.1,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 366261.9,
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
          "id": "636216cf59475b737a92dc1489ca91ad6aa83086",
          "message": "Merge pull request #707 from LoveDaisy/goal/refactor-collapsed-rank-1-curves-to-base-space-f\n\nRefactor collapsed rank-1 curves to base-space fiber integration and dominant witness",
          "timestamp": "2026-12-04T16:39:08+08:00",
          "tree_id": "0ac7e142ce9965008ab90b91283b61d66783efa4",
          "url": "https://github.com/LoveDaisy/Lumice/commit/636216cf59475b737a92dc1489ca91ad6aa83086"
        },
        "date": 1796374029150,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 324769.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 543291.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 530958.9,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 336609.9,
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
          "id": "d537802d0114bcfca15f113ac16090b069c55e40",
          "message": "Merge pull request #706 from LoveDaisy/goal/fix-inspector-fiber-focus-handoff-profile-labels\n\nFix Inspector Fiber focus handoff, profile labels, and direct sky-point states",
          "timestamp": "2026-12-04T16:54:48+08:00",
          "tree_id": "dd67ca5e1e8d4202c1b3fb2568119ab8b7ffed5e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d537802d0114bcfca15f113ac16090b069c55e40"
        },
        "date": 1796374843826,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 311411.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 541810.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 396121,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 309388.4,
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
          "id": "e242faeed6e94eadc55e5641416d1da33c4c2d0c",
          "message": "Merge pull request #708 from LoveDaisy/goal/add-multi-wavelength-along-curve-tir-root-findin\n\nfeat(analyze): spectral TIR events and collapsed fiber integrals",
          "timestamp": "2026-12-04T19:25:33+08:00",
          "tree_id": "05db90aca957cda8387ca10f779cce50090f5b34",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e242faeed6e94eadc55e5641416d1da33c4c2d0c"
        },
        "date": 1796384312908,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 324480.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 505972.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 368000.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 309489.7,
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
          "id": "8384ac2f0f6d86282b32448fb20b612c5d34c9bd",
          "message": "Merge pull request #709 from LoveDaisy/goal/expose-collapsed-arc-fibration-witness-crystal-a\n\nExpose collapsed-arc fibration, witness crystal, and Q^2 fiber in Path Inspector",
          "timestamp": "2026-12-04T20:55:35+08:00",
          "tree_id": "3c5c8d046f61c8bc585bb5238db436650f046e5d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/8384ac2f0f6d86282b32448fb20b612c5d34c9bd"
        },
        "date": 1796389654749,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 346346.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 509419.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 368142.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 309828.2,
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
          "id": "d0979a15a777475d73e128acaaee8b1fbb8e758a",
          "message": "Merge pull request #710 from LoveDaisy/goal/link-spectral-profiles-and-multi-wavelength-crit\n\nfeat(inspector): link spectral profiles and critical events",
          "timestamp": "2026-12-04T23:36:14+08:00",
          "tree_id": "dc9ade57b29055ed6329569eb691da7ba30f6e4a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d0979a15a777475d73e128acaaee8b1fbb8e758a"
        },
        "date": 1796399324451,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 343635.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 507947.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 534400.3,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 475283.7,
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
          "id": "33d1e7cdb88998b130d7a4c22c087e4146b130cd",
          "message": "Merge pull request #715 from LoveDaisy/goal/document-2d-non-caustic-bright-ribbons-in-doc-an\n\nDocument 2D non-caustic bright ribbons in doc/analytic",
          "timestamp": "2026-12-05T11:13:08+08:00",
          "tree_id": "bd9f9ece609a6c804a81a64fdae2c3db0c7b2d28",
          "url": "https://github.com/LoveDaisy/Lumice/commit/33d1e7cdb88998b130d7a4c22c087e4146b130cd"
        },
        "date": 1796440923210,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 285127.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 508137.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 528795.7,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 309660.9,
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
          "id": "f172d222f2202d345e9c5e06276a8a55c07b7cf3",
          "message": "Merge pull request #716 from LoveDaisy/goal/polish-analyze-main-workspace-ux-dropdowns-toolt\n\nPolish Analyze main workspace UX, dropdowns, tooltips, and busy feedback",
          "timestamp": "2026-12-05T12:45:19+08:00",
          "tree_id": "4223098faf16409177de1fe0951f5bfe3aee87d2",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f172d222f2202d345e9c5e06276a8a55c07b7cf3"
        },
        "date": 1796446857784,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 315193.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 507459.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 532410.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 310153.6,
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
          "id": "e0a408e616b7ab4cec3be8b0cbc1870fe294cfd6",
          "message": "Merge pull request #718 from LoveDaisy/goal/add-inspector-bottom-status-bar-and-u-sphere-sky\n\nAdd Inspector status footer and synchronized Sky Map pane",
          "timestamp": "2026-12-05T14:35:28+08:00",
          "tree_id": "7c17dbf52f06d75c0ff9464f8d8c0a4d9bdc5bf7",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e0a408e616b7ab4cec3be8b0cbc1870fe294cfd6"
        },
        "date": 1796453084524,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 251924.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 542550.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 532724.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 332304.6,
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
          "id": "5404d0c710fa59f078598c5b2f836df96042c891",
          "message": "Merge pull request #717 from LoveDaisy/goal/optimize-collapsed-rank-1-fibration-and-lazy-fib\n\nOptimize collapsed rank-1 fibration and lazy fiber samples",
          "timestamp": "2026-12-05T17:13:48+08:00",
          "tree_id": "b5ba91e03a5778e78e476e0234af0256339b0a6d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/5404d0c710fa59f078598c5b2f836df96042c891"
        },
        "date": 1796462469322,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 359902.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 506873.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 364711.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 368403.4,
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
          "id": "b1594ebffc4cfab857e375949cc95e1995a7aa89",
          "message": "Merge pull request #719 from LoveDaisy/goal/add-1d-jacobian-collapsed-area-decomposition-and\n\nAdd 1D Jacobian, collapsed area decomposition, and fiber reachability diagnostics (ABI v475)",
          "timestamp": "2026-12-05T19:14:24+08:00",
          "tree_id": "95c56b221b32fe1d6a06a8af8a1c1ac5c58a7282",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b1594ebffc4cfab857e375949cc95e1995a7aa89"
        },
        "date": 1796470117767,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 303871.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 508096.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 535779.4,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 346205.7,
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
          "id": "6aab531871eb9cca2ccf37f584b70bc2b5f16ab9",
          "message": "Merge pull request #720 from LoveDaisy/goal/redesign-inspector-profile-plot-with-unified-log\n\nUnify Inspector profile factors, log axes and Fiber diagnostics",
          "timestamp": "2026-12-05T21:07:45+08:00",
          "tree_id": "8c1d36671d138c9f5b4deb4d8f8b46966be63c40",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6aab531871eb9cca2ccf37f584b70bc2b5f16ab9"
        },
        "date": 1796476744780,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 275641.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 507234.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 427034.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 311005.1,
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
          "id": "6ef5e435b456a1858e5e1a5b817073722ace1257",
          "message": "Merge pull request #721 from LoveDaisy/goal/add-priority-queue-curve-refinement-engine-and-a\n\nRefine analytic arc curves worst-first and insert structural events",
          "timestamp": "2026-12-05T22:08:47+08:00",
          "tree_id": "52ccd5842c2871c95f8887b7b49464501a27c02e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6ef5e435b456a1858e5e1a5b817073722ace1257"
        },
        "date": 1796480177566,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 315964.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 510033.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 390981.1,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 310718.7,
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
          "id": "163b58e2b070afd0ae264b8e1df443b1beb5524c",
          "message": "Merge pull request #722 from LoveDaisy/goal/add-3d-so-3-fiber-corridor-splitting-and-geodesi\n\nfeat(analytic): refine SO(3) sky-fiber profiles and physical cutoffs",
          "timestamp": "2026-12-06T00:17:14+08:00",
          "tree_id": "7df4cc5318c954aea95f84d5c8ca2628aa764311",
          "url": "https://github.com/LoveDaisy/Lumice/commit/163b58e2b070afd0ae264b8e1df443b1beb5524c"
        },
        "date": 1796487854745,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 329478.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 505998.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 582895.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 305138.8,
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
          "id": "88d5e7093560a63980e3947cc7d4fb62d99f7ef1",
          "message": "Merge pull request #724 from LoveDaisy/goal/fix-scanfiber-quadrature-error-gating-to-elimina\n\nBound collapsed-fiber spectral quadrature error and split TIR corners",
          "timestamp": "2026-12-06T06:49:07+08:00",
          "tree_id": "5a2bbe0c855cc18747b710e1b1721e6cb3bca0ce",
          "url": "https://github.com/LoveDaisy/Lumice/commit/88d5e7093560a63980e3947cc7d4fb62d99f7ef1"
        },
        "date": 1796511273168,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 359386.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 508821.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 579729.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 333758.2,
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
          "id": "ee59296a4aca7229560c756d01e2896a4cf5a276",
          "message": "Merge pull request #723 from LoveDaisy/goal/unify-analyze-gui-controls-default-inspector-sky\n\nUnify Analyze controls and decouple TIR overlays",
          "timestamp": "2026-12-06T07:19:21+08:00",
          "tree_id": "3b59c923722e4517c8dd5291b9a09db300bf3cbc",
          "url": "https://github.com/LoveDaisy/Lumice/commit/ee59296a4aca7229560c756d01e2896a4cf5a276"
        },
        "date": 1796513194796,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 242238.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 506693.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 530786.8,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 309902.7,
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
          "id": "2d4350db599031d7bc5a05f9ef369b3ce96ca50f",
          "message": "Merge pull request #725 from LoveDaisy/goal/cross-and-stitch-nondegenerate-transverse-x-junc\n\nCross and stitch nondegenerate transverse X-junctions in 2D caustic continuation",
          "timestamp": "2026-12-06T10:47:58+08:00",
          "tree_id": "49e17bdd5ca1d0e50eeca3f1c11b9a145dd3ec70",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2d4350db599031d7bc5a05f9ef369b3ce96ca50f"
        },
        "date": 1796525679621,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 400497.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 507436.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 535332.7,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 480302.4,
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
          "id": "72642cfaa135bf386c7792388e1205a23ca02e81",
          "message": "Merge pull request #726 from LoveDaisy/goal/fix-point-image-fold-noise-stitch-open-fiber-arc\n\nFix point-image profiles and open fiber continuity",
          "timestamp": "2026-12-06T13:28:24+08:00",
          "tree_id": "0c826b24dd89c6b8832a5ef2563ff6439d8c45d6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/72642cfaa135bf386c7792388e1205a23ca02e81"
        },
        "date": 1796535766926,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 337668.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 507336.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 529149,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 307222.7,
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
          "id": "72691808ac6bc28f3ebd9cfd2559e6c9c0332f44",
          "message": "Merge pull request #727 from LoveDaisy/goal/purify-collapsed-tir-events-and-add-native-chira\n\nfix(analyze): purify collapsed TIR events and reuse native chiral mirrors",
          "timestamp": "2026-12-06T16:56:34+08:00",
          "tree_id": "3f5673690bc36f1726b0543fbc3f78701faf734b",
          "url": "https://github.com/LoveDaisy/Lumice/commit/72691808ac6bc28f3ebd9cfd2559e6c9c0332f44"
        },
        "date": 1796548438599,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 321383.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 507408.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 537112.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 352621.4,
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
          "id": "1912866b3d5c97ac9ee57b8f2a63abc5b8f404ae",
          "message": "Merge pull request #728 from LoveDaisy/goal/add-density-aware-curve-refinement-across-all-cu\n\nAdd density-aware curve refinement across all curve kinds and fit Q^2 fiber x-axis",
          "timestamp": "2026-12-06T18:18:38+08:00",
          "tree_id": "b0886f1bb1db04315f9d5a361e95aa1c3e84601a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1912866b3d5c97ac9ee57b8f2a63abc5b8f404ae"
        },
        "date": 1796553026647,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 328719.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 505481.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 527834.5,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 456662.1,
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
          "id": "a21c1911893558c27d4e3002f71821fd85b12bfd",
          "message": "Merge pull request #729 from LoveDaisy/goal/lumice-tasuke-goal\n\nLumice 发版文档改述为 Tasuke Goal",
          "timestamp": "2026-12-07T17:57:42+08:00",
          "tree_id": "09009db4a5c723cef831cfc6c80e105721164c71",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a21c1911893558c27d4e3002f71821fd85b12bfd"
        },
        "date": 1796637921624,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 389097.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 506636.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 367089.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 306861.8,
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
          "id": "c81fefa77ac32c272ace891e52658781cc2c9fe1",
          "message": "Merge pull request #730 from LoveDaisy/goal/use-destructive-stop-button-tone-across-analyze\n\nfix(gui): unify Analyze Stop actions with destructive tone",
          "timestamp": "2026-12-07T19:06:36+08:00",
          "tree_id": "2b759e4e54efecaf5844245a511bf271fdd27c2d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/c81fefa77ac32c272ace891e52658781cc2c9fe1"
        },
        "date": 1796642040939,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 414586.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 508664.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 545854.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 308208.7,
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
          "id": "ff36c8bee359cfb60cb25ef851bcb0a6793295af",
          "message": "Merge pull request #732 from LoveDaisy/goal/fix-lowitz-2pi-zenith-1d-boundary-poles-and-graz\n\nfix(analyze): complete Lowitz torus and remove grazing singularities",
          "timestamp": "2026-12-07T20:09:17+08:00",
          "tree_id": "8b28ced94e2b2c920c338e2f814d0a9a3439a6c4",
          "url": "https://github.com/LoveDaisy/Lumice/commit/ff36c8bee359cfb60cb25ef851bcb0a6793295af"
        },
        "date": 1796645847239,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 437472,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 508783.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 530062.5,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 285448.9,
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
          "id": "4cff413e9e0cea9811cbf7c5a147a691edfc820c",
          "message": "Merge pull request #731 from LoveDaisy/goal/polish-inspector-profile-axis-poles-loop-centeri\n\nfix(inspector): adaptive profile axes, pole rendering and centered loops",
          "timestamp": "2026-12-07T20:39:35+08:00",
          "tree_id": "4c0332a45cee3aa68883933b24ab809212a45408",
          "url": "https://github.com/LoveDaisy/Lumice/commit/4cff413e9e0cea9811cbf7c5a147a691edfc820c"
        },
        "date": 1796648075754,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 269822.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 507441.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 536110.2,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 285753.6,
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
          "id": "2a45f7e2dc517f18e70eea315ea6141131e76675",
          "message": "Merge pull request #733 from LoveDaisy/goal/add-live-raypath-list-filtering-and-polish-analy\n\nfeat(gui): live-filter raypaths and clarify Analyze interactions",
          "timestamp": "2026-12-07T22:17:46+08:00",
          "tree_id": "3c58295411409aac27d1aeddcd598f54976696c4",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2a45f7e2dc517f18e70eea315ea6141131e76675"
        },
        "date": 1796653573654,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 377313.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 507475.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 534767.3,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 309293.7,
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
          "id": "2d2d03b4c1ec4e8b2670ff053e09e92378fc026c",
          "message": "Merge pull request #734 from LoveDaisy/goal/promote-analyze-v2-mathematical-theory-and-roadm\n\nPromote Analyze v2 mathematical theory and roadmap to formal docs",
          "timestamp": "2026-12-07T23:16:42+08:00",
          "tree_id": "24488bb360bcb525c99905de128cfb74db06b990",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2d2d03b4c1ec4e8b2670ff053e09e92378fc026c"
        },
        "date": 1796657101427,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 310503.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 506703,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 536211.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 361475.3,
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
          "id": "26eaae9d171a79965ac46f54a894d1dac7e2b7c1",
          "message": "Merge pull request #735 from LoveDaisy/goal/gate-preview-right-drag-roll-on-globe-and-backfi\n\nGate preview right-drag roll on Globe and backfill 4.7.8 CHANGELOG",
          "timestamp": "2026-12-08T01:23:49+08:00",
          "tree_id": "c3304570d56e7aca67c089601e121814cacbb9a9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/26eaae9d171a79965ac46f54a894d1dac7e2b7c1"
        },
        "date": 1796664707176,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 332249.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 505533.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 426239.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 441929.4,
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
          "id": "299b1b4c2e4539f8287ef9990bc5be5ee7d1f381",
          "message": "Merge pull request #736 from LoveDaisy/goal/redesign-edit-entry-crystal-preview-with-3d-eule\n\nRedesign Edit Entry crystal preview with 3D Euler generator portrait",
          "timestamp": "2026-12-08T01:51:33+08:00",
          "tree_id": "75ef0a67fa9cfd082d3b7f114a3dd93ceca6983c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/299b1b4c2e4539f8287ef9990bc5be5ee7d1f381"
        },
        "date": 1796666758658,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 336052,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 508643.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 532224,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 308836.8,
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
          "id": "77bb8593baa3124957af7866105fa30f9e582215",
          "message": "Merge pull request #737 from LoveDaisy/goal/add-o-3-equivalent-raypath-theory-doc-core-engin\n\nAdd O(3) equivalent-raypath theory doc, core engine, and C API v478",
          "timestamp": "2026-12-08T02:23:15+08:00",
          "tree_id": "60a3eb20924ceea930a2437984ec463767e53e24",
          "url": "https://github.com/LoveDaisy/Lumice/commit/77bb8593baa3124957af7866105fa30f9e582215"
        },
        "date": 1796669513107,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 336064.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 509883.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 527671.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 307146.5,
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
          "id": "d05aee88564ddaaced3fa984b5a9d76f8ea3b168",
          "message": "Merge pull request #742 from LoveDaisy/goal/add-filter-equivalent-path-chip-clusters-reverse\n\nAdd Filter equivalent-path Chip clusters, reverse shortcut, and v7 .lmc read compat",
          "timestamp": "2026-12-08T03:50:04+08:00",
          "tree_id": "aa858cfacf6ed743d0d2fa4aa0e2070ccde96bec",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d05aee88564ddaaced3fa984b5a9d76f8ea3b168"
        },
        "date": 1796673429389,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 382839.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 543281.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 534643,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 365104.6,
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
          "id": "cad737923a140302851c1096e99edfad492b675f",
          "message": "Merge pull request #743 from LoveDaisy/goal/polish-3d-crystal-generator-preview-and-filter-e\n\nPolish 3D crystal generator preview and Filter equivalent-path copy",
          "timestamp": "2026-12-08T09:47:13+08:00",
          "tree_id": "3ed140981d1d007220b683efc5cb1af05a4645e1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/cad737923a140302851c1096e99edfad492b675f"
        },
        "date": 1796695311427,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 322673.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 543311,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 567631.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 489783.8,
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
          "id": "1854de1c36a22efa5d8439c3704033d569fc4b9f",
          "message": "Merge pull request #744 from LoveDaisy/goal/cut-release-5-0-0\n\nCut release 5.0.0",
          "timestamp": "2026-12-08T12:42:40+08:00",
          "tree_id": "d953b4c5532107fb444f3574d6fa35ab9b793f00",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1854de1c36a22efa5d8439c3704033d569fc4b9f"
        },
        "date": 1796705437019,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 430779.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 510643.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 581778.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 309403.9,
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
          "id": "3de7d0f33644b30e0144e05a4c4870901d5eb96a",
          "message": "Merge pull request #745 from LoveDaisy/goal/unblock-the-windows-release-import-check\n\nfix(release): recognize MSVC satellite runtime imports",
          "timestamp": "2026-12-08T17:12:12+08:00",
          "tree_id": "8fedffe8d7ef2fd371c0958311475064ce6249b6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3de7d0f33644b30e0144e05a4c4870901d5eb96a"
        },
        "date": 1796721717665,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 311795,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 510115,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 366240.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 358385.9,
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
          "id": "6f03efe823bd83bcfd11eb13eaff2cbfb44dfab5",
          "message": "Merge pull request #746 from LoveDaisy/goal/harden-macos-notarization-against-polling-timeou\n\nfix(release): retry transient notarization wait failures",
          "timestamp": "2026-12-08T18:22:52+08:00",
          "tree_id": "f07c909c955e184f31941507313c6dae622e23c8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6f03efe823bd83bcfd11eb13eaff2cbfb44dfab5"
        },
        "date": 1796725837673,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 288201,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 508762.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 429449.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 308951.4,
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
          "id": "00fd6be736e0efaf8ab208e9f62fb56891aee678",
          "message": "Merge pull request #747 from LoveDaisy/goal/keep-dependencies-out-of-the-install-tree\n\nfix(cmake): keep dependency files out of install prefix",
          "timestamp": "2026-12-08T19:18:58+08:00",
          "tree_id": "4f69445e3d909d75c74dd42f33cfcc5cfe08abf1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/00fd6be736e0efaf8ab208e9f62fb56891aee678"
        },
        "date": 1796729192097,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 387095.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 510721.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 331010.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 310308.1,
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
          "id": "200a0430b25f1d1a2c13430a11eeb8d5bd282857",
          "message": "Merge pull request #748 from LoveDaisy/goal/sync-path-inspector-doc-with-independent-main-pi\n\nSync path-inspector doc with independent main-picture layers",
          "timestamp": "2026-12-08T20:28:35+08:00",
          "tree_id": "95f93308fb3799022c023bbc0fef41dca2194332",
          "url": "https://github.com/LoveDaisy/Lumice/commit/200a0430b25f1d1a2c13430a11eeb8d5bd282857"
        },
        "date": 1796733366437,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 344000,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 510057.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 532530.1,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 504762.7,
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
          "id": "9e094ee462c6f0bcda73ac71611ba71ab25f30b5",
          "message": "Merge pull request #750 from LoveDaisy/goal/refactor-2d-caustic-x-junctions-with-two-stage-h\n\nRefactor 2D caustic X-junctions with two-stage Hessian pairing",
          "timestamp": "2026-12-08T22:05:03+08:00",
          "tree_id": "ac2c28a91bf665a6a55a124ccc7d058d80bc6eab",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9e094ee462c6f0bcda73ac71611ba71ab25f30b5"
        },
        "date": 1796739306522,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 448697.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 508971.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 430030.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 493365.2,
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
          "id": "d91932a4b9ed64db188f63947f6767781978cdd6",
          "message": "Merge pull request #751 from LoveDaisy/goal/teach-the-build-ruler-about-slow-cache-hits\n\nTeach the build ruler about slow cache hits",
          "timestamp": "2026-12-08T23:56:40+08:00",
          "tree_id": "6a016fddbd3952e612283f17800952b33a6be16b",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d91932a4b9ed64db188f63947f6767781978cdd6"
        },
        "date": 1796746498702,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 369459.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 508789.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 534536.8,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 478496.2,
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
          "id": "a1032e9d25c9afd96aab2b93eba10dea6fe56c8a",
          "message": "Merge pull request #749 from LoveDaisy/goal/remove-the-unused-tl-expected-dependency\n\nRemove the unused tl-expected dependency",
          "timestamp": "2026-12-09T00:14:13+08:00",
          "tree_id": "ece8e22150cd8b3b0f9af010c1eceefcdbc04905",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a1032e9d25c9afd96aab2b93eba10dea6fe56c8a"
        },
        "date": 1796747026918,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 316633.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 508666.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 560164.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 304692.2,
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
          "id": "222ba8591dd089359cf6aa6a29039fb3c28ee912",
          "message": "Merge pull request #752 from LoveDaisy/goal/add-divergent-light-core-math-header-and-bandsum\n\nAdd divergent light core math header and BandSum oracle",
          "timestamp": "2026-12-09T00:41:58+08:00",
          "tree_id": "5cc205c1db8fe80798b61ab0a3b9f6eea087c865",
          "url": "https://github.com/LoveDaisy/Lumice/commit/222ba8591dd089359cf6aa6a29039fb3c28ee912"
        },
        "date": 1796748617350,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 267128.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 509396.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 369140.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 364148.9,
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
          "id": "5627e1ced497301bab75658f1854a8845a8b3f1e",
          "message": "Merge pull request #753 from LoveDaisy/goal/retire-staged-mode-unify-renderappframe-and-add\n\nRetire Staged mode, unify RenderAppFrame, and add gui_unit_test to quick",
          "timestamp": "2026-12-09T03:31:04+08:00",
          "tree_id": "d3517aa21a4a4dc700618e378b393e0556ba3111",
          "url": "https://github.com/LoveDaisy/Lumice/commit/5627e1ced497301bab75658f1854a8845a8b3f1e"
        },
        "date": 1796759249996,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 290132.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 507680.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 544546.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 382156,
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
          "id": "f455cd741398cd3f71e9b208d6a2fc289ff791cc",
          "message": "Merge pull request #754 from LoveDaisy/goal/add-lamp-schema-lightgeometry-c-api-v500-and-cpu\n\nAdd lamp schema, LightGeometry C API v500, and CPU divergent simulation",
          "timestamp": "2026-12-09T04:08:18+08:00",
          "tree_id": "0aa4dbb6fb6d5bc2d2beccb17da7f7914e8fc06e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f455cd741398cd3f71e9b208d6a2fc289ff791cc"
        },
        "date": 1796761495071,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 369691.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 499818.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 418227.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 307134.2,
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
          "id": "d2adcb7d79480ed70cf41734dc666ae71f0b345d",
          "message": "Merge pull request #755 from LoveDaisy/goal/add-render-component-kit-shared-gui-test-harness\n\nAdd Render component kit, shared GUI test harness, and bare-ImGui ratchet",
          "timestamp": "2026-12-09T04:38:08+08:00",
          "tree_id": "e4058849240b8fa045af2a642f1f9b9dfefae461",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d2adcb7d79480ed70cf41734dc666ae71f0b345d"
        },
        "date": 1796762835357,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 416413.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 501653.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 420236.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 361330,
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
          "id": "e1e1a2b13e7f8d7c6f9cc6fd4f8132764c065396",
          "message": "Merge pull request #756 from LoveDaisy/goal/add-stable-entryid-stableidpool-entryeditorprese\n\nAdd stable EntryId/StableIdPool, EntryEditorPresenter, ActiveEntry Duplicate, and slim entry tests",
          "timestamp": "2026-12-09T09:13:55+08:00",
          "tree_id": "6070fd129821163c518d9432ad550913aae5b263",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e1e1a2b13e7f8d7c6f9cc6fd4f8132764c065396"
        },
        "date": 1796779883068,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 285356.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 503009.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 421134.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 465438.2,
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
          "id": "0427ad4058d4a56f3978467c68ffdab7d5df08dd",
          "message": "Merge pull request #757 from LoveDaisy/goal/split-oversized-path-inspector-test-to-fit-60s-w\n\nSplit oversized path_inspector test to fit 60s watchdog",
          "timestamp": "2026-12-09T09:58:41+08:00",
          "tree_id": "69e4b8f8d2d553afba12dcab5824f7e6232c2555",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0427ad4058d4a56f3978467c68ffdab7d5df08dd"
        },
        "date": 1796782046620,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 340814.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 499638.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 522365.1,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 305530.1,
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
          "id": "4203943b4d18efa398d82d2aef0ca415e0b48865",
          "message": "Merge pull request #759 from LoveDaisy/goal/temporarily-raise-macos-e2e-slow-performance-bud\n\nTemporarily raise macOS e2e-slow-performance budget for slow runners",
          "timestamp": "2026-12-09T12:11:48+08:00",
          "tree_id": "b0e65d13af2f0fac381a6fe4c771a5d4a603de56",
          "url": "https://github.com/LoveDaisy/Lumice/commit/4203943b4d18efa398d82d2aef0ca415e0b48865"
        },
        "date": 1796789966533,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 319675.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 499200.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 529207.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 306973.3,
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
          "id": "6debf4b4eafaa4ae75834587623a7ec0e23a058d",
          "message": "Merge pull request #758 from LoveDaisy/goal/add-metal-and-cuda-divergent-light-backends-with\n\nAdd Metal and CUDA divergent light backends with parity and E2E tests",
          "timestamp": "2026-12-09T12:29:29+08:00",
          "tree_id": "238697b2bdd8a6e862371a6a4146238fac51bb6f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6debf4b4eafaa4ae75834587623a7ec0e23a058d"
        },
        "date": 1796791319668,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 272314.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 500273.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 454180.3,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 366492.1,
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
          "id": "9cf4d6406c6cc96a2d11bda8fcbbeabf186b19db",
          "message": "Merge pull request #760 from LoveDaisy/goal/migrate-edit-modals-and-crystal-cards-to-compone\n\nMigrate edit_modals and crystal cards to components, slim edit/filter GUI tests",
          "timestamp": "2026-12-09T14:02:40+08:00",
          "tree_id": "ff70f3f93739790e527df416d7f36cdac2d810e1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9cf4d6406c6cc96a2d11bda8fcbbeabf186b19db"
        },
        "date": 1796796993353,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 334733.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 501005.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 361684.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 306941.2,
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
          "id": "9e53cc1a889d11f87ac593acf51fdcdbce501aa2",
          "message": "Merge pull request #762 from LoveDaisy/goal/polish-crystal-cards-edit-entry-analyze-list-and\n\nPolish crystal cards, Edit Entry, Analyze list, and Link cues",
          "timestamp": "2026-12-09T18:52:34+08:00",
          "tree_id": "2453c772df752340f091216937c7e4adde40ad15",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9e53cc1a889d11f87ac593acf51fdcdbce501aa2"
        },
        "date": 1796814186220,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 369068,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 536638.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 526147.5,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 297163.7,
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
          "id": "29b1b8469240207ff2e8dc506cef2ec76a7b03b9",
          "message": "Merge pull request #761 from LoveDaisy/goal/soften-ci-duration-gate-slim-slow-tests-harden-l\n\nSoften CI duration gate, slim slow tests, harden Linux apt",
          "timestamp": "2026-12-09T19:07:23+08:00",
          "tree_id": "f90d5a06a4f411a827d56308cec8cdfc7b87e1ea",
          "url": "https://github.com/LoveDaisy/Lumice/commit/29b1b8469240207ff2e8dc506cef2ec76a7b03b9"
        },
        "date": 1796815022472,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 359185.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 501638.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 527433,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 384877.4,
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
          "id": "e3a4cff246876b30b8d45baed881894a4c3f3bba",
          "message": "Merge pull request #763 from LoveDaisy/goal/split-file-io-into-headless-presenter-codecs-and\n\nSplit file_io into headless presenter codecs and slim file GUI tests",
          "timestamp": "2026-12-09T19:39:11+08:00",
          "tree_id": "52054819f08eee62e5737d8a249025cb2732372d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e3a4cff246876b30b8d45baed881894a4c3f3bba"
        },
        "date": 1796816523008,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 334362,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 499070.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 527339.8,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 367632.2,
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
          "id": "36929305fa380fb0a7078329937bbe2c5bcad93a",
          "message": "Merge pull request #764 from LoveDaisy/goal/extract-colorclasspresenter-migrate-colors-to-dr\n\nExtract ColorClassPresenter, migrate Colors to DrawCardList, slim tests",
          "timestamp": "2026-12-09T21:12:30+08:00",
          "tree_id": "5c8fd989764425bf6e4d015819a87c98cb19c4f9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/36929305fa380fb0a7078329937bbe2c5bcad93a"
        },
        "date": 1796822131651,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 435770.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 536605.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 522331.3,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 456907.8,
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
          "id": "842b71b8f1ad20fe394c25a85daeff09e1c416fd",
          "message": "Merge pull request #765 from LoveDaisy/goal/migrate-fieldschema-defaults-summary-and-redesig\n\nMigrate FieldSchema/Defaults/Summary and redesign Spectrum non-modal",
          "timestamp": "2026-12-10T00:28:09+08:00",
          "tree_id": "9ad4dd0b9554ee7fd69e4d73b826c812943a1cc1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/842b71b8f1ad20fe394c25a85daeff09e1c416fd"
        },
        "date": 1796833871944,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 304118.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 500773.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 359401.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 365524.4,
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
          "id": "d2b6347f0475d5d6e5c80889f345d66c23078d36",
          "message": "Merge pull request #766 from LoveDaisy/goal/extract-rendersessionpresenter-and-fakeengineses\n\nExtract RenderSessionPresenter and FakeEngineSession, slim lifecycle tests",
          "timestamp": "2026-12-10T01:56:47+08:00",
          "tree_id": "ee422c94a9fb8e49aad3447810ab4b3bf028ac4b",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d2b6347f0475d5d6e5c80889f345d66c23078d36"
        },
        "date": 1796839173678,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 375838.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 501047.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 528852,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 366897.1,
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
          "id": "f493f32953e83c1c0ef0b5fec4cd5126ba644a1d",
          "message": "Merge pull request #767 from LoveDaisy/goal/unify-armedmode-and-escape-router-promote-render\n\nUnify ArmedMode and Escape router, promote Render views to strict",
          "timestamp": "2026-12-10T03:43:30+08:00",
          "tree_id": "e9b0a9179778557f91fdcbd2e0ddf10eab75f7e2",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f493f32953e83c1c0ef0b5fec4cd5126ba644a1d"
        },
        "date": 1796845607085,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 316359.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 501055,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 417990.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 364797,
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
          "id": "f0a9eb80947383ec476f90a3dde0a98099fcb073",
          "message": "Merge pull request #768 from LoveDaisy/goal/style-native-main-window-titlebar-dark-on-macos\n\nStyle native main-window titlebar dark on macOS and Windows",
          "timestamp": "2026-12-10T09:29:46+08:00",
          "tree_id": "01d6f15f121a2b2dd82bdb2a48bae2f3f95dc317",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f0a9eb80947383ec476f90a3dde0a98099fcb073"
        },
        "date": 1796866404930,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 286577.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 499737.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 526581.2,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 331975.3,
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
          "id": "3d4ff7bbc27144f27e4a15e2e7106f84964de3c8",
          "message": "Merge pull request #769 from LoveDaisy/goal/polish-cardlist-drag-dimming-and-floating-titleb\n\nPolish CardList drag/dimming and floating titlebars",
          "timestamp": "2026-12-10T10:12:55+08:00",
          "tree_id": "a47ad8c5c43b04d5e18f4c09e03093014923895e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3d4ff7bbc27144f27e4a15e2e7106f84964de3c8"
        },
        "date": 1796869123170,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 402910.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 499770.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 359313.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 366333.6,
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
          "id": "7d0fe5cebfd0a318ea04b3325f877567033d189c",
          "message": "Merge pull request #770 from LoveDaisy/goal/use-n-ids-in-analyze-list-and-gate-run-analyze-o\n\nUse #N IDs in Analyze list and gate Run Analyze on clean Run",
          "timestamp": "2026-12-10T11:17:44+08:00",
          "tree_id": "2cb5ec8e42b8fcfd23ef8f3a5279408e62cba47a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/7d0fe5cebfd0a318ea04b3325f877567033d189c"
        },
        "date": 1796872844750,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 338764.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 499114.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 362424.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 306314.1,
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
          "id": "9ec2d64a2b5258ac5ad8a352e489f5983c587873",
          "message": "Merge pull request #771 from LoveDaisy/goal/fix-random-skeleton-classification-and-guard-lar\n\nFix Random skeleton classification and guard large-angle blur envelopes",
          "timestamp": "2026-12-10T22:56:31+08:00",
          "tree_id": "7379306c06e2f373ec9cadc657dfde614c94eec3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9ec2d64a2b5258ac5ad8a352e489f5983c587873"
        },
        "date": 1796914765857,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 298337.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 538088.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 521566.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 362540.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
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
          "id": "ab73dccde5f9f36162d9599e10b674ec95e2a17a",
          "message": "Merge pull request #653 from LoveDaisy/feat/policy-gate-timebomb-fixture\n\ntest(scripts): decouple tracker policy-gate fixtures from the wall clock",
          "timestamp": "2026-11-26T03:04:35+08:00",
          "tree_id": "4a8e9b71faed5f6dd968776cdd6079439ec02f62",
          "url": "https://github.com/LoveDaisy/Lumice/commit/ab73dccde5f9f36162d9599e10b674ec95e2a17a"
        },
        "date": 1795634562446,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 918954.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1005534.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 838915.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 557161.4,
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
          "id": "846c30008635ac506d0664114c44b96142b87da4",
          "message": "Merge pull request #651 from LoveDaisy/feat/caustic-marker-declutter\n\nfix(analyze-map): declutter caustic markers with own layer group and pile aggregation",
          "timestamp": "2026-11-26T03:35:17+08:00",
          "tree_id": "d7afd09f3cd1e70dcff66b286135f5160cf3c1c4",
          "url": "https://github.com/LoveDaisy/Lumice/commit/846c30008635ac506d0664114c44b96142b87da4"
        },
        "date": 1795636855028,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1120737.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1012651.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 763185.8,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 876669.1,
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
          "id": "2075f95b8a98f5716d7e6792cb070ecfae282307",
          "message": "Merge pull request #655 from LoveDaisy/feat/raypath-layers-ui\n\nfeat(analyze-map): themed table replaces the bare layer switches",
          "timestamp": "2026-11-26T07:44:03+08:00",
          "tree_id": "c35f36bd1be756dc2a2d06b06323bb86c8b3c330",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2075f95b8a98f5716d7e6792cb070ecfae282307"
        },
        "date": 1795650918705,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1032424.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1013515.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 895444.2,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 694297.5,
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
          "id": "b8fe6c8550932e7aff53ee851f4ba48b9ed93f40",
          "message": "Merge pull request #652 from LoveDaisy/feat/rho-deep-tail-curve\n\nfix(gui): rho curve reads log densities on an independent axis; adopt the interpretive branch",
          "timestamp": "2026-11-26T09:02:03+08:00",
          "tree_id": "22ed15e99f07f7620cb8b9a1a189970bf09e1edf",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b8fe6c8550932e7aff53ee851f4ba48b9ed93f40"
        },
        "date": 1795656445798,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 864650.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1011989.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1036353.9,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 973566.3,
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
          "id": "6f2d696ad1743bef647f6647b1b87f3bdb7e276d",
          "message": "Merge pull request #658 from LoveDaisy/feat/parry-survey-nonterminal-hang\n\ntest(gui): single-source the survey partial-budget note (Parry survey hang verdict)",
          "timestamp": "2026-11-26T17:24:07+08:00",
          "tree_id": "5db2995bb95caa5a58cf49210337423e630afc4d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6f2d696ad1743bef647f6647b1b87f3bdb7e276d"
        },
        "date": 1795686117428,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 896422.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1010951.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 803151.3,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 702833.3,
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
          "id": "ade1b7284b5b65885cc0128475b9945a45d1cf42",
          "message": "Merge pull request #659 from LoveDaisy/feat/arc-recovery-engine\n\nfeat: ordered fold-arc recovery — the caustic cards become drawable, pickable arcs",
          "timestamp": "2026-11-26T23:28:25+08:00",
          "tree_id": "256b9d8575ae467edf24be35717238970dfd46e2",
          "url": "https://github.com/LoveDaisy/Lumice/commit/ade1b7284b5b65885cc0128475b9945a45d1cf42"
        },
        "date": 1795708856205,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 953686.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1009873.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1038205.7,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 689083.7,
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
          "id": "69d5e0e8d16b6a7134876bbf120530716abe9acc",
          "message": "Merge pull request #660 from LoveDaisy/goal/add-2d-j-0-caustic-continuation-and-posecurve-in\n\nfeat(analytic): add 2D J=0 caustic continuation and unified PoseCurve",
          "timestamp": "2026-11-27T20:18:13+08:00",
          "tree_id": "92cce1de4d6d2d6168871034b0d63f748257f900",
          "url": "https://github.com/LoveDaisy/Lumice/commit/69d5e0e8d16b6a7134876bbf120530716abe9acc"
        },
        "date": 1795782968750,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 779320.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1007526.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1022869.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 580805.4,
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
          "id": "db80d09847e73993c42c92dd86a70188c8154bf8",
          "message": "Merge pull request #661 from LoveDaisy/goal/refactor-caustic-continuation-to-o-1-residual-co\n\nrefactor(analytic): switch caustic continuation to O(1) J_reg contract and split modules",
          "timestamp": "2026-11-28T02:30:54+08:00",
          "tree_id": "7d2b9b61cdb956630a349cb546570bdbeeea9683",
          "url": "https://github.com/LoveDaisy/Lumice/commit/db80d09847e73993c42c92dd86a70188c8154bf8"
        },
        "date": 1795805362324,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 883676,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1008714.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1035862.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 579958.6,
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
          "id": "6d2a8a79915f62a319ee93debc11f4f69a027dc5",
          "message": "Merge pull request #663 from LoveDaisy/chore/duration-budget-unblock\n\nRaise ctest phase budgets: macOS 560->660, Ubuntu x86_64 360->420 (transitional)",
          "timestamp": "2026-11-28T12:43:40+08:00",
          "tree_id": "0b672b4dc85982dc426c9700348a861ed3cb42c9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6d2a8a79915f62a319ee93debc11f4f69a027dc5"
        },
        "date": 1795842343122,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1213154.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1005251.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1033468.8,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 574837.2,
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
          "id": "f6818f15b3c4692f2442f1cc67388528deb0556a",
          "message": "Merge pull request #662 from LoveDaisy/goal/add-pathintrinsic-cached-per-path-intrinsic-obje\n\nAdd PathIntrinsic: cached per-path intrinsic object over verified analytic assets",
          "timestamp": "2026-11-28T13:10:01+08:00",
          "tree_id": "3f13d52cd70cf6532691fe2533e37147bd73f5bb",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f6818f15b3c4692f2442f1cc67388528deb0556a"
        },
        "date": 1795843712603,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1010739.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1010781.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 839787.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 586849,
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
          "id": "45ae9033274b82965bdb6ce727f413a1ee80ac2d",
          "message": "Merge pull request #664 from LoveDaisy/goal/add-axisposedensity-exact-pose-density-for-all-a\n\nAdd AxisPoseDensity: exact pose density for all AxisDistribution types",
          "timestamp": "2026-11-28T13:44:48+08:00",
          "tree_id": "87de178a912fdc0dea12eaf3ddc139b17c8b8606",
          "url": "https://github.com/LoveDaisy/Lumice/commit/45ae9033274b82965bdb6ce727f413a1ee80ac2d"
        },
        "date": 1795845383616,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 901093.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1011275.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 717866.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 699285,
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
          "id": "7522f1f29792ff614c719977648b7540d06fe56d",
          "message": "Merge pull request #665 from LoveDaisy/goal/add-skyblurfield-pose-covariance-pushforward-bri\n\nAdd SkyBlurField: pose-covariance pushforward bridging distribution and skeleton",
          "timestamp": "2026-11-28T14:59:02+08:00",
          "tree_id": "e0da2beaa3fd78cd6344e699f682e3c8f854163f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/7522f1f29792ff614c719977648b7540d06fe56d"
        },
        "date": 1795850389690,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 867759.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1013220.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1035247.1,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 582759.8,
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
          "id": "f887f0b8e61374964089b72fcd59f1fefebbf864",
          "message": "Merge pull request #666 from LoveDaisy/goal/add-curveprofile-per-node-physical-profile-with\n\nAdd CurveProfile: per-node physical profile with multi-lambda TIR along PoseCurve",
          "timestamp": "2026-11-28T16:08:37+08:00",
          "tree_id": "23bdb5dbe2778cba8771517b6bb25802b5f446ee",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f887f0b8e61374964089b72fcd59f1fefebbf864"
        },
        "date": 1795854308365,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1033122,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1006757.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1031713.3,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 692730.4,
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
          "id": "20e10457911e2268e8dd848f21ea0b623505d2af",
          "message": "Merge pull request #667 from LoveDaisy/goal/analyze\n\n按审计清单整体退役旧 analyze 栈测试",
          "timestamp": "2026-11-28T23:51:10+08:00",
          "tree_id": "5e7e7d826074b3dd37f4d865b750ef2bcd8d1e62",
          "url": "https://github.com/LoveDaisy/Lumice/commit/20e10457911e2268e8dd848f21ea0b623505d2af"
        },
        "date": 1795881511251,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1012527.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1011754.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1051823.4,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 921306,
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
          "id": "70dda9574544802c694f797db371a6c915332fce",
          "message": "Merge pull request #668 from LoveDaisy/goal/analyze-v2-goal-3a-c\n\nAnalyze v2 Goal 3a：四对象新 C 能力面",
          "timestamp": "2026-11-29T10:41:00+08:00",
          "tree_id": "209c9c5ddbbea7e7ae1370ae142bbee7e501b2c8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/70dda9574544802c694f797db371a6c915332fce"
        },
        "date": 1795920521211,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 926277.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1010428.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 839224.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 701989.5,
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
          "id": "def32ad4fe97ac4e391acf8b85ccc993bd4f6858",
          "message": "Merge pull request #669 from LoveDaisy/goal/build-test-build-sh-t-test-sh\n\n重构 build/test 脚本边界：build.sh 去 -t，测试权归 test.sh",
          "timestamp": "2026-11-29T13:08:46+08:00",
          "tree_id": "06650fc4f0f14b809043e9e94b9076816887402a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/def32ad4fe97ac4e391acf8b85ccc993bd4f6858"
        },
        "date": 1795929368646,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 891893.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1080028.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1035425.4,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 705678.4,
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
          "id": "5e83f5818db40c60a6b4320b9317ea3a6c418c0e",
          "message": "Merge pull request #670 from LoveDaisy/goal/analyze-v2-goal-3b-1-imgui-viewmodel\n\nfeat(analyze): framework-free presenter core (Goal 3b-1)",
          "timestamp": "2026-11-29T13:50:37+08:00",
          "tree_id": "fc0eefbae5cbad0784ab6a1ded4cc855ce0d0097",
          "url": "https://github.com/LoveDaisy/Lumice/commit/5e83f5818db40c60a6b4320b9317ea3a6c418c0e"
        },
        "date": 1795931868892,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1058112.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1010878.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 839859.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 697403.4,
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
          "id": "f21dee986b67c1e62b74f93eeaacdadbd4be600b",
          "message": "Merge pull request #671 from LoveDaisy/goal/make-retained-frame-preview-texture-test-determi-608e020e\n\nMake retained-frame preview texture test deterministic",
          "timestamp": "2026-11-29T15:24:42+08:00",
          "tree_id": "3126652cfccde5ca492014fb7159f170e22108e3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f21dee986b67c1e62b74f93eeaacdadbd4be600b"
        },
        "date": 1795937759459,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 804046.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1011927,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 724274.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 586774.6,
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
          "id": "d2375a3b3d8602ef36671b2f896f9d7b22aa0be9",
          "message": "Merge pull request #672 from LoveDaisy/goal/load-aware-quick-gate-with-mechanical-inconclusi\n\nLoad-aware quick gate with mechanical inconclusive rule",
          "timestamp": "2026-11-29T22:52:41+08:00",
          "tree_id": "58d38b2561d2f642ce34022165be61545e6e78f7",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d2375a3b3d8602ef36671b2f896f9d7b22aa0be9"
        },
        "date": 1795964374655,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 871968.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1079198.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1041025.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 634133.3,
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
          "id": "e94f682836edda782e084c8fb392a98336eeedea",
          "message": "Merge pull request #673 from LoveDaisy/goal/correctness-pool-determinization-semantic-audit\n\nCorrectness-pool determinization: semantic audit then per-class fix",
          "timestamp": "2026-11-30T05:04:08+08:00",
          "tree_id": "919246ba6d2ccbbda83b3ccfc09225d55a56b2fe",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e94f682836edda782e084c8fb392a98336eeedea"
        },
        "date": 1795987168436,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 926398.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1006441.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1034826.2,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 617852.6,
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
          "id": "3045e0903c9e417b0783698ebbee4cb8905e5bf5",
          "message": "Merge pull request #674 from LoveDaisy/goal/gui-spec\n\ndocs(gui): shared GUI controls design and bare-ImGui adoption spec",
          "timestamp": "2026-11-30T15:01:34+08:00",
          "tree_id": "0ba9db2ee579c181c0e43a4f13928e6cb19aea0c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3045e0903c9e417b0783698ebbee4cb8905e5bf5"
        },
        "date": 1796022554028,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 808662.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1010543.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 720773.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 595031.4,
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
          "id": "193533a3b638d3ad08a2bdb37c6c8ad74546ad9c",
          "message": "Merge pull request #675 from LoveDaisy/goal/analyze-v2-3b-2-d-p-presenter\n\nAnalyze v2 3b-2：D_P 临界点地形 + presenter 六项能力义务",
          "timestamp": "2026-11-30T16:27:54+08:00",
          "tree_id": "ac85c6e2b76266c99a9e5f9318c6426ef0b7fc00",
          "url": "https://github.com/LoveDaisy/Lumice/commit/193533a3b638d3ad08a2bdb37c6c8ad74546ad9c"
        },
        "date": 1796027750979,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 951896.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1009605.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1040080.9,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 589396.7,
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
          "id": "004d7691417a1fd31efd4314a9b8cd08b89da543",
          "message": "Merge pull request #680 from LoveDaisy/goal/analyze-v2-3c-1-bandsum-v2-axisposedensity-analy\n\nAnalyze v2 3c-1:BandSum 接入 v2 AxisPoseDensity(analytic 适配 + lumice_analyze.h C 面 + presenter 薄封装)",
          "timestamp": "2026-12-01T23:12:15+08:00",
          "tree_id": "c5531026216664cd9370c75816f64afbca9891c6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/004d7691417a1fd31efd4314a9b8cd08b89da543"
        },
        "date": 1796138466554,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 829792.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1009775.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1040387,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 616135.9,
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
          "id": "7f5aaff5408ebd5454815117dba80082a963f391",
          "message": "Merge pull request #681 from LoveDaisy/goal/analyze-v2-3c-2-gui-imgui-analyze\n\nfeat(gui): add shared interaction components and bare-ImGui gate",
          "timestamp": "2026-12-02T03:08:23+08:00",
          "tree_id": "016a0e08731dac3739fe9e968059e4518f6caf87",
          "url": "https://github.com/LoveDaisy/Lumice/commit/7f5aaff5408ebd5454815117dba80082a963f391"
        },
        "date": 1796152708407,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 914801.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1014122.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1040545.1,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 578648.1,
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
          "id": "4d7da5945d11869c3fbcb46e290a226924d54d69",
          "message": "Merge pull request #682 from LoveDaisy/goal/analyze-v2-3c-3-path-inspector-analyzeruntime-wi\n\nAnalyze v2 3c-3:Path Inspector 纯增量(AnalyzeRuntime + 首波四无状态视图 + Wide/Compact 双布局)",
          "timestamp": "2026-12-02T07:08:37+08:00",
          "tree_id": "9c178b7688cb4ecc50630c1bffecae0ee7fc1986",
          "url": "https://github.com/LoveDaisy/Lumice/commit/4d7da5945d11869c3fbcb46e290a226924d54d69"
        },
        "date": 1796167124929,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 842672.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1011909.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1038902.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 586339.9,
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
          "id": "c1453022b574e8089c05a0be9ebcb799e91d5c47",
          "message": "Merge pull request #683 from LoveDaisy/goal/quick\n\nquick 闸零等窗:正确性层移除负载窗口机制",
          "timestamp": "2026-12-02T08:18:22+08:00",
          "tree_id": "3112dbba6c67862e74c85f233adf261eff0e3452",
          "url": "https://github.com/LoveDaisy/Lumice/commit/c1453022b574e8089c05a0be9ebcb799e91d5c47"
        },
        "date": 1796171176672,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 725606.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1011744.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1043957.4,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 619093.8,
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
          "id": "fe8bb619a75178eb9d4a8cfc8d836c3dca6f06a7",
          "message": "Merge pull request #684 from LoveDaisy/goal/port-locked-e2e-python-environment-to-main\n\nPort locked e2e Python environment to main",
          "timestamp": "2026-12-02T09:12:42+08:00",
          "tree_id": "264d02cdf265e34b635d7eba2b801a64f5ab5783",
          "url": "https://github.com/LoveDaisy/Lumice/commit/fe8bb619a75178eb9d4a8cfc8d836c3dca6f06a7"
        },
        "date": 1796174455278,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 965379.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1011590.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1041597.1,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 601430.9,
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
          "id": "9345c55f068a5c490b07356c211fbe1789f6446f",
          "message": "Merge pull request #685 from LoveDaisy/goal/quick-closing-build-gui-ci-gui\n\ntest: close locally with a complete parallel GUI pool",
          "timestamp": "2026-12-02T10:06:25+08:00",
          "tree_id": "04c64e9639024205cf619a6dde9e2946c38dd743",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9345c55f068a5c490b07356c211fbe1789f6446f"
        },
        "date": 1796177649192,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1130366.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1010173.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 840419.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 582044.5,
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
          "id": "9a79855655770e6122de25e61bcf5ff0086a27a0",
          "message": "Merge pull request #686 from LoveDaisy/goal/analyze-v2-3c-4-analyze-gui-23k\n\nfeat(analyze): switch workspace to v2 base and retire the old Analyze GUI",
          "timestamp": "2026-12-02T12:04:14+08:00",
          "tree_id": "03adbac0c1cdf7466d2b11b00eda4d9b56ab9390",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9a79855655770e6122de25e61bcf5ff0086a27a0"
        },
        "date": 1796185212199,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 828815.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1012873.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1034523.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 905074,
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
          "id": "94303ce87b9b78f9a2c39aedab15fb1919a481e5",
          "message": "Merge pull request #687 from LoveDaisy/goal/harden-test-environment-spaced-paths-cmake-pytes\n\nHarden test environment: spaced paths, CMake pytest, composite OOM",
          "timestamp": "2026-12-02T15:37:37+08:00",
          "tree_id": "f65633a6e86f191179a6d5f247603cdf292b9dca",
          "url": "https://github.com/LoveDaisy/Lumice/commit/94303ce87b9b78f9a2c39aedab15fb1919a481e5"
        },
        "date": 1796197467427,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 783724.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1014647.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1037190.8,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 582043.7,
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
          "id": "5baf4646d69c0bfe0f5295e874466992ede84560",
          "message": "Merge pull request #688 from LoveDaisy/goal/retire-legacy-raypath-stack-c-api-cli-and-obsole\n\nRetire legacy raypath stack, C API, CLI, and obsolete tests",
          "timestamp": "2026-12-02T18:38:33+08:00",
          "tree_id": "b4350b294f079fb6efa5900c70570b730e895609",
          "url": "https://github.com/LoveDaisy/Lumice/commit/5baf4646d69c0bfe0f5295e874466992ede84560"
        },
        "date": 1796208842357,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1159946.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1015137,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1049248.8,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 701136.7,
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
          "id": "499b5d08ccbc4981fe24a5abc7d727675814b41c",
          "message": "Merge pull request #689 from LoveDaisy/goal/restore-analyze-3-column-layout-main-camera-gest\n\nRestore Analyze 3-column layout, main camera gestures, and shared 3D orbit",
          "timestamp": "2026-12-03T00:02:19+08:00",
          "tree_id": "cc4bef361d52016146cec455662926ddc1b1322e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/499b5d08ccbc4981fe24a5abc7d727675814b41c"
        },
        "date": 1796228036291,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 748706.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1013860.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1110914.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 579382.1,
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
          "id": "515c7a70cae633f099a6ecc442bf68dd681cb2fb",
          "message": "Merge pull request #690 from LoveDaisy/goal/fuse-analyze-sky-map-into-main-picture-with-asyn\n\nFuse Analyze Sky Map into main picture with async cache",
          "timestamp": "2026-12-03T03:12:17+08:00",
          "tree_id": "e474bbf0464ac5b44c9a3261e2cc73fcdef47330",
          "url": "https://github.com/LoveDaisy/Lumice/commit/515c7a70cae633f099a6ecc442bf68dd681cb2fb"
        },
        "date": 1796239519666,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1214597.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1015944.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 784750.7,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 953313.4,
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
          "id": "b550e4ad4f4280c9efd14443f1b27c2a15af60ef",
          "message": "Merge pull request #695 from LoveDaisy/goal/redesign-path-inspector-with-red-layout-1d-curve\n\nRedesign Path Inspector with red layout, 1D curve, and 3D crystal frames",
          "timestamp": "2026-12-03T04:14:10+08:00",
          "tree_id": "055aa3d180a526bf55daac41a4bb52e15a2ee4a6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b550e4ad4f4280c9efd14443f1b27c2a15af60ef"
        },
        "date": 1796242890016,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 882749.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1015876.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1039953.2,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 578087.8,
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
          "id": "e4efb2f0d19d1c9c17723947960b0be385b58805",
          "message": "Merge pull request #696 from LoveDaisy/goal/implement-interactive-3d-u-sphere-globe-in-path\n\nImplement interactive 3D u-Sphere Globe in Path Inspector",
          "timestamp": "2026-12-03T05:02:37+08:00",
          "tree_id": "45a1bd33391eeba6852e15bcfe3e5af4abcc003a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e4efb2f0d19d1c9c17723947960b0be385b58805"
        },
        "date": 1796246069339,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 916150.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1012413,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 727368.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 928868.1,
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
          "id": "f2b546988b767b2a6739333f328d26dc27fd2ca1",
          "message": "Merge pull request #697 from LoveDaisy/goal/fix-analyze-direction-signs-and-wire-p-b-d-symme\n\nFix Analyze direction signs and wire P/B/D symmetry expansion",
          "timestamp": "2026-12-03T12:40:14+08:00",
          "tree_id": "34c61bbd9f149c8bc62b408bf017698f9c25ddb5",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f2b546988b767b2a6739333f328d26dc27fd2ca1"
        },
        "date": 1796273634034,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 907019.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1014460,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 727099.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 680762.7,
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
          "id": "8dd5f3872ac538f33e0baaf999137ade2fa926ab",
          "message": "Merge pull request #699 from LoveDaisy/goal/unify-render-analyze-3-column-shell-and-polish-a\n\nUnify Render/Analyze 3-column shell and polish Analyze main workspace",
          "timestamp": "2026-12-03T13:57:11+08:00",
          "tree_id": "a390e318fcc32a7814b165ca80975bccbe566904",
          "url": "https://github.com/LoveDaisy/Lumice/commit/8dd5f3872ac538f33e0baaf999137ade2fa926ab"
        },
        "date": 1796277989449,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 893051.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1018267.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1155022.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 583637.6,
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
          "id": "391efd0ef052efe39fe5afe7b514131aea69d726",
          "message": "Merge pull request #701 from LoveDaisy/goal/polish-path-inspector-views-vertical-rho-legend\n\nPolish Path Inspector views: vertical rho legend, X-Ray crystal, u-Sphere overlays",
          "timestamp": "2026-12-03T15:28:29+08:00",
          "tree_id": "81dd2099880bf916f4431b5e57193e3221e0abd9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/391efd0ef052efe39fe5afe7b514131aea69d726"
        },
        "date": 1796283873684,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 814116.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1015387.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1041892.9,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 581592.6,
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
          "id": "85180b682413229b5c8cfbc3c133573f0f948427",
          "message": "Merge pull request #702 from LoveDaisy/goal/upgrade-bandsum-to-dual-fisheye-grid-smooth-deco\n\nUpgrade BandSum to dual-fisheye grid, smooth decoupled bandwidth, and CPU multithreading",
          "timestamp": "2026-12-03T22:34:54+08:00",
          "tree_id": "db0597bc08cae43761940fa7290e4bff7ca976f0",
          "url": "https://github.com/LoveDaisy/Lumice/commit/85180b682413229b5c8cfbc3c133573f0f948427"
        },
        "date": 1796309383797,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1094430.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1016133.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1074987.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 538519.8,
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
          "id": "4042a92e03f0ebc831654d2a1f6b3ad00295c614",
          "message": "Merge pull request #703 from LoveDaisy/goal/redesign-analyze-main-workspace-flow-unified-can\n\nRedesign Analyze main workspace flow, unified canvas layers, and visualization palette",
          "timestamp": "2026-12-03T23:57:24+08:00",
          "tree_id": "f6b185e1e4f12b087eba7926f4274df775de32f3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/4042a92e03f0ebc831654d2a1f6b3ad00295c614"
        },
        "date": 1796314433364,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 962237.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1014683.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1044491.5,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 593726.2,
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
          "id": "947e728042884c101e483edb560791062d714f7f",
          "message": "Merge pull request #704 from LoveDaisy/goal/redesign-path-inspector-arc-fiber-context-flow-a\n\nRedesign Path Inspector Arc/Fiber context flow and polish 3D Crystal and u-Sphere panes",
          "timestamp": "2026-12-04T01:26:28+08:00",
          "tree_id": "1bf5383fa8abf59b6b0aeb3db69b15d034d62309",
          "url": "https://github.com/LoveDaisy/Lumice/commit/947e728042884c101e483edb560791062d714f7f"
        },
        "date": 1796319744588,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 811093,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1017016.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 808894.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) Platinum 8370C CPU @ 2.80GHz\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 586786.4,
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
          "id": "b830a768b5b70951476d63306263a2fcaeb99293",
          "message": "Merge pull request #705 from LoveDaisy/goal/smooth-collapsed-rank-1-fiber-tracking-in-causti\n\nSmooth collapsed rank-1 fiber tracking in caustic continuation (eliminate 3-1-6 jagged artifacts)",
          "timestamp": "2026-12-04T03:19:35+08:00",
          "tree_id": "029295a197a66e2cbd18ab2c15ce02b5f011e72e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b830a768b5b70951476d63306263a2fcaeb99293"
        },
        "date": 1796326175397,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 992696.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1014938.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1042333.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 694732.5,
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
          "id": "636216cf59475b737a92dc1489ca91ad6aa83086",
          "message": "Merge pull request #707 from LoveDaisy/goal/refactor-collapsed-rank-1-curves-to-base-space-f\n\nRefactor collapsed rank-1 curves to base-space fiber integration and dominant witness",
          "timestamp": "2026-12-04T16:39:08+08:00",
          "tree_id": "0ac7e142ce9965008ab90b91283b61d66783efa4",
          "url": "https://github.com/LoveDaisy/Lumice/commit/636216cf59475b737a92dc1489ca91ad6aa83086"
        },
        "date": 1796374035405,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 914135.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1088443,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1049171.4,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 621192.4,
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
          "id": "d537802d0114bcfca15f113ac16090b069c55e40",
          "message": "Merge pull request #706 from LoveDaisy/goal/fix-inspector-fiber-focus-handoff-profile-labels\n\nFix Inspector Fiber focus handoff, profile labels, and direct sky-point states",
          "timestamp": "2026-12-04T16:54:48+08:00",
          "tree_id": "dd67ca5e1e8d4202c1b3fb2568119ab8b7ffed5e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d537802d0114bcfca15f113ac16090b069c55e40"
        },
        "date": 1796374847046,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 954473.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1087510.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 766630.1,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 585451.2,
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
          "id": "e242faeed6e94eadc55e5641416d1da33c4c2d0c",
          "message": "Merge pull request #708 from LoveDaisy/goal/add-multi-wavelength-along-curve-tir-root-findin\n\nfeat(analyze): spectral TIR events and collapsed fiber integrals",
          "timestamp": "2026-12-04T19:25:33+08:00",
          "tree_id": "05db90aca957cda8387ca10f779cce50090f5b34",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e242faeed6e94eadc55e5641416d1da33c4c2d0c"
        },
        "date": 1796384319103,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 884210.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1010182.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 723508.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 590722.8,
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
          "id": "8384ac2f0f6d86282b32448fb20b612c5d34c9bd",
          "message": "Merge pull request #709 from LoveDaisy/goal/expose-collapsed-arc-fibration-witness-crystal-a\n\nExpose collapsed-arc fibration, witness crystal, and Q^2 fiber in Path Inspector",
          "timestamp": "2026-12-04T20:55:35+08:00",
          "tree_id": "3c5c8d046f61c8bc585bb5238db436650f046e5d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/8384ac2f0f6d86282b32448fb20b612c5d34c9bd"
        },
        "date": 1796389661407,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 921508.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1020428,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 727286.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 578463,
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
          "id": "d0979a15a777475d73e128acaaee8b1fbb8e758a",
          "message": "Merge pull request #710 from LoveDaisy/goal/link-spectral-profiles-and-multi-wavelength-crit\n\nfeat(inspector): link spectral profiles and critical events",
          "timestamp": "2026-12-04T23:36:14+08:00",
          "tree_id": "dc9ade57b29055ed6329569eb691da7ba30f6e4a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d0979a15a777475d73e128acaaee8b1fbb8e758a"
        },
        "date": 1796399331095,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 869451,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1016186.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1042808.8,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 894166.9,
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
          "id": "33d1e7cdb88998b130d7a4c22c087e4146b130cd",
          "message": "Merge pull request #715 from LoveDaisy/goal/document-2d-non-caustic-bright-ribbons-in-doc-an\n\nDocument 2D non-caustic bright ribbons in doc/analytic",
          "timestamp": "2026-12-05T11:13:08+08:00",
          "tree_id": "bd9f9ece609a6c804a81a64fdae2c3db0c7b2d28",
          "url": "https://github.com/LoveDaisy/Lumice/commit/33d1e7cdb88998b130d7a4c22c087e4146b130cd"
        },
        "date": 1796440926491,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 882265.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1017908.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1045427,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 582507.6,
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
          "id": "f172d222f2202d345e9c5e06276a8a55c07b7cf3",
          "message": "Merge pull request #716 from LoveDaisy/goal/polish-analyze-main-workspace-ux-dropdowns-toolt\n\nPolish Analyze main workspace UX, dropdowns, tooltips, and busy feedback",
          "timestamp": "2026-12-05T12:45:19+08:00",
          "tree_id": "4223098faf16409177de1fe0951f5bfe3aee87d2",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f172d222f2202d345e9c5e06276a8a55c07b7cf3"
        },
        "date": 1796446861839,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 868486.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1016053.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1044530.3,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 589650,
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
          "id": "e0a408e616b7ab4cec3be8b0cbc1870fe294cfd6",
          "message": "Merge pull request #718 from LoveDaisy/goal/add-inspector-bottom-status-bar-and-u-sphere-sky\n\nAdd Inspector status footer and synchronized Sky Map pane",
          "timestamp": "2026-12-05T14:35:28+08:00",
          "tree_id": "7c17dbf52f06d75c0ff9464f8d8c0a4d9bdc5bf7",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e0a408e616b7ab4cec3be8b0cbc1870fe294cfd6"
        },
        "date": 1796453090796,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 885803.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1087166.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1046364,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 609630.6,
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
          "id": "5404d0c710fa59f078598c5b2f836df96042c891",
          "message": "Merge pull request #717 from LoveDaisy/goal/optimize-collapsed-rank-1-fibration-and-lazy-fib\n\nOptimize collapsed rank-1 fibration and lazy fiber samples",
          "timestamp": "2026-12-05T17:13:48+08:00",
          "tree_id": "b5ba91e03a5778e78e476e0234af0256339b0a6d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/5404d0c710fa59f078598c5b2f836df96042c891"
        },
        "date": 1796462475961,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1067119.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1017257,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 722426.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 690917.2,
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
          "id": "b1594ebffc4cfab857e375949cc95e1995a7aa89",
          "message": "Merge pull request #719 from LoveDaisy/goal/add-1d-jacobian-collapsed-area-decomposition-and\n\nAdd 1D Jacobian, collapsed area decomposition, and fiber reachability diagnostics (ABI v475)",
          "timestamp": "2026-12-05T19:14:24+08:00",
          "tree_id": "95c56b221b32fe1d6a06a8af8a1c1ac5c58a7282",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b1594ebffc4cfab857e375949cc95e1995a7aa89"
        },
        "date": 1796470123812,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 850217.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1018294.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1042506.3,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 646878.5,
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
          "id": "6aab531871eb9cca2ccf37f584b70bc2b5f16ab9",
          "message": "Merge pull request #720 from LoveDaisy/goal/redesign-inspector-profile-plot-with-unified-log\n\nUnify Inspector profile factors, log axes and Fiber diagnostics",
          "timestamp": "2026-12-05T21:07:45+08:00",
          "tree_id": "8c1d36671d138c9f5b4deb4d8f8b46966be63c40",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6aab531871eb9cca2ccf37f584b70bc2b5f16ab9"
        },
        "date": 1796476747916,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 845788,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1008818.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 845684.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 585732,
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
          "id": "6ef5e435b456a1858e5e1a5b817073722ace1257",
          "message": "Merge pull request #721 from LoveDaisy/goal/add-priority-queue-curve-refinement-engine-and-a\n\nRefine analytic arc curves worst-first and insert structural events",
          "timestamp": "2026-12-05T22:08:47+08:00",
          "tree_id": "52ccd5842c2871c95f8887b7b49464501a27c02e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6ef5e435b456a1858e5e1a5b817073722ace1257"
        },
        "date": 1796480184124,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 871549.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1020760.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 764344.7,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 583705.8,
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
          "id": "163b58e2b070afd0ae264b8e1df443b1beb5524c",
          "message": "Merge pull request #722 from LoveDaisy/goal/add-3d-so-3-fiber-corridor-splitting-and-geodesi\n\nfeat(analytic): refine SO(3) sky-fiber profiles and physical cutoffs",
          "timestamp": "2026-12-06T00:17:14+08:00",
          "tree_id": "7df4cc5318c954aea95f84d5c8ca2628aa764311",
          "url": "https://github.com/LoveDaisy/Lumice/commit/163b58e2b070afd0ae264b8e1df443b1beb5524c"
        },
        "date": 1796487858008,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 868577.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1017022.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1163449,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 576764.6,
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
          "id": "88d5e7093560a63980e3947cc7d4fb62d99f7ef1",
          "message": "Merge pull request #724 from LoveDaisy/goal/fix-scanfiber-quadrature-error-gating-to-elimina\n\nBound collapsed-fiber spectral quadrature error and split TIR corners",
          "timestamp": "2026-12-06T06:49:07+08:00",
          "tree_id": "5a2bbe0c855cc18747b710e1b1721e6cb3bca0ce",
          "url": "https://github.com/LoveDaisy/Lumice/commit/88d5e7093560a63980e3947cc7d4fb62d99f7ef1"
        },
        "date": 1796511278904,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 987799.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1018674.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1103164.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 637313.2,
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
          "id": "ee59296a4aca7229560c756d01e2896a4cf5a276",
          "message": "Merge pull request #723 from LoveDaisy/goal/unify-analyze-gui-controls-default-inspector-sky\n\nUnify Analyze controls and decouple TIR overlays",
          "timestamp": "2026-12-06T07:19:21+08:00",
          "tree_id": "3b59c923722e4517c8dd5291b9a09db300bf3cbc",
          "url": "https://github.com/LoveDaisy/Lumice/commit/ee59296a4aca7229560c756d01e2896a4cf5a276"
        },
        "date": 1796513200733,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 794013,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1012111.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1043392.2,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 582301,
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
          "id": "2d4350db599031d7bc5a05f9ef369b3ce96ca50f",
          "message": "Merge pull request #725 from LoveDaisy/goal/cross-and-stitch-nondegenerate-transverse-x-junc\n\nCross and stitch nondegenerate transverse X-junctions in 2D caustic continuation",
          "timestamp": "2026-12-06T10:47:58+08:00",
          "tree_id": "49e17bdd5ca1d0e50eeca3f1c11b9a145dd3ec70",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2d4350db599031d7bc5a05f9ef369b3ce96ca50f"
        },
        "date": 1796525685808,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1060865.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1013584.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1051546.5,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 920103.2,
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
          "id": "72642cfaa135bf386c7792388e1205a23ca02e81",
          "message": "Merge pull request #726 from LoveDaisy/goal/fix-point-image-fold-noise-stitch-open-fiber-arc\n\nFix point-image profiles and open fiber continuity",
          "timestamp": "2026-12-06T13:28:24+08:00",
          "tree_id": "0c826b24dd89c6b8832a5ef2563ff6439d8c45d6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/72642cfaa135bf386c7792388e1205a23ca02e81"
        },
        "date": 1796535771191,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1073837.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1014224.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1037240.1,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 584306.9,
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
          "id": "72691808ac6bc28f3ebd9cfd2559e6c9c0332f44",
          "message": "Merge pull request #727 from LoveDaisy/goal/purify-collapsed-tir-events-and-add-native-chira\n\nfix(analyze): purify collapsed TIR events and reuse native chiral mirrors",
          "timestamp": "2026-12-06T16:56:34+08:00",
          "tree_id": "3f5673690bc36f1726b0543fbc3f78701faf734b",
          "url": "https://github.com/LoveDaisy/Lumice/commit/72691808ac6bc28f3ebd9cfd2559e6c9c0332f44"
        },
        "date": 1796548444668,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 936514.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1013442.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1071391.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 637298.5,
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
          "id": "1912866b3d5c97ac9ee57b8f2a63abc5b8f404ae",
          "message": "Merge pull request #728 from LoveDaisy/goal/add-density-aware-curve-refinement-across-all-cu\n\nAdd density-aware curve refinement across all curve kinds and fit Q^2 fiber x-axis",
          "timestamp": "2026-12-06T18:18:38+08:00",
          "tree_id": "b0886f1bb1db04315f9d5a361e95aa1c3e84601a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1912866b3d5c97ac9ee57b8f2a63abc5b8f404ae"
        },
        "date": 1796553032704,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 995954.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1013166.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1042404.8,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 888113.3,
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
          "id": "a21c1911893558c27d4e3002f71821fd85b12bfd",
          "message": "Merge pull request #729 from LoveDaisy/goal/lumice-tasuke-goal\n\nLumice 发版文档改述为 Tasuke Goal",
          "timestamp": "2026-12-07T17:57:42+08:00",
          "tree_id": "09009db4a5c723cef831cfc6c80e105721164c71",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a21c1911893558c27d4e3002f71821fd85b12bfd"
        },
        "date": 1796637926314,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 898960.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1013390,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 726090.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 589620.5,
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
          "id": "c81fefa77ac32c272ace891e52658781cc2c9fe1",
          "message": "Merge pull request #730 from LoveDaisy/goal/use-destructive-stop-button-tone-across-analyze\n\nfix(gui): unify Analyze Stop actions with destructive tone",
          "timestamp": "2026-12-07T19:06:36+08:00",
          "tree_id": "2b759e4e54efecaf5844245a511bf271fdd27c2d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/c81fefa77ac32c272ace891e52658781cc2c9fe1"
        },
        "date": 1796642046877,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1206706.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1018691.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1069861.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 583367.7,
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
          "id": "ff36c8bee359cfb60cb25ef851bcb0a6793295af",
          "message": "Merge pull request #732 from LoveDaisy/goal/fix-lowitz-2pi-zenith-1d-boundary-poles-and-graz\n\nfix(analyze): complete Lowitz torus and remove grazing singularities",
          "timestamp": "2026-12-07T20:09:17+08:00",
          "tree_id": "8b28ced94e2b2c920c338e2f814d0a9a3439a6c4",
          "url": "https://github.com/LoveDaisy/Lumice/commit/ff36c8bee359cfb60cb25ef851bcb0a6793295af"
        },
        "date": 1796645853891,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1169002.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1012766.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1035747,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 538980.1,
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
          "id": "4cff413e9e0cea9811cbf7c5a147a691edfc820c",
          "message": "Merge pull request #731 from LoveDaisy/goal/polish-inspector-profile-axis-poles-loop-centeri\n\nfix(inspector): adaptive profile axes, pole rendering and centered loops",
          "timestamp": "2026-12-07T20:39:35+08:00",
          "tree_id": "4c0332a45cee3aa68883933b24ab809212a45408",
          "url": "https://github.com/LoveDaisy/Lumice/commit/4cff413e9e0cea9811cbf7c5a147a691edfc820c"
        },
        "date": 1796648081235,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 800573.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1015230.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1052214.7,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 546144.9,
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
          "id": "2a45f7e2dc517f18e70eea315ea6141131e76675",
          "message": "Merge pull request #733 from LoveDaisy/goal/add-live-raypath-list-filtering-and-polish-analy\n\nfeat(gui): live-filter raypaths and clarify Analyze interactions",
          "timestamp": "2026-12-07T22:17:46+08:00",
          "tree_id": "3c58295411409aac27d1aeddcd598f54976696c4",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2a45f7e2dc517f18e70eea315ea6141131e76675"
        },
        "date": 1796653581031,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 911000.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1016871.1,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1050281.7,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 587557.8,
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
          "id": "2d2d03b4c1ec4e8b2670ff053e09e92378fc026c",
          "message": "Merge pull request #734 from LoveDaisy/goal/promote-analyze-v2-mathematical-theory-and-roadm\n\nPromote Analyze v2 mathematical theory and roadmap to formal docs",
          "timestamp": "2026-12-07T23:16:42+08:00",
          "tree_id": "24488bb360bcb525c99905de128cfb74db06b990",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2d2d03b4c1ec4e8b2670ff053e09e92378fc026c"
        },
        "date": 1796657106415,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 851744.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1014729.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1055112.8,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 691121.4,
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
          "id": "26eaae9d171a79965ac46f54a894d1dac7e2b7c1",
          "message": "Merge pull request #735 from LoveDaisy/goal/gate-preview-right-drag-roll-on-globe-and-backfi\n\nGate preview right-drag roll on Globe and backfill 4.7.8 CHANGELOG",
          "timestamp": "2026-12-08T01:23:49+08:00",
          "tree_id": "c3304570d56e7aca67c089601e121814cacbb9a9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/26eaae9d171a79965ac46f54a894d1dac7e2b7c1"
        },
        "date": 1796664712446,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 920694.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1015538,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 841519.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 860603.4,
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
          "id": "299b1b4c2e4539f8287ef9990bc5be5ee7d1f381",
          "message": "Merge pull request #736 from LoveDaisy/goal/redesign-edit-entry-crystal-preview-with-3d-eule\n\nRedesign Edit Entry crystal preview with 3D Euler generator portrait",
          "timestamp": "2026-12-08T01:51:33+08:00",
          "tree_id": "75ef0a67fa9cfd082d3b7f114a3dd93ceca6983c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/299b1b4c2e4539f8287ef9990bc5be5ee7d1f381"
        },
        "date": 1796666765334,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 907220.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1018502,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1037968.4,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 584763,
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
          "id": "77bb8593baa3124957af7866105fa30f9e582215",
          "message": "Merge pull request #737 from LoveDaisy/goal/add-o-3-equivalent-raypath-theory-doc-core-engin\n\nAdd O(3) equivalent-raypath theory doc, core engine, and C API v478",
          "timestamp": "2026-12-08T02:23:15+08:00",
          "tree_id": "60a3eb20924ceea930a2437984ec463767e53e24",
          "url": "https://github.com/LoveDaisy/Lumice/commit/77bb8593baa3124957af7866105fa30f9e582215"
        },
        "date": 1796669519338,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 955395.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1018996.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1040446.9,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 580923.9,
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
          "id": "d05aee88564ddaaced3fa984b5a9d76f8ea3b168",
          "message": "Merge pull request #742 from LoveDaisy/goal/add-filter-equivalent-path-chip-clusters-reverse\n\nAdd Filter equivalent-path Chip clusters, reverse shortcut, and v7 .lmc read compat",
          "timestamp": "2026-12-08T03:50:04+08:00",
          "tree_id": "aa858cfacf6ed743d0d2fa4aa0e2070ccde96bec",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d05aee88564ddaaced3fa984b5a9d76f8ea3b168"
        },
        "date": 1796673436549,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1204790.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1090773,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1038295.7,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 691795.3,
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
          "id": "cad737923a140302851c1096e99edfad492b675f",
          "message": "Merge pull request #743 from LoveDaisy/goal/polish-3d-crystal-generator-preview-and-filter-e\n\nPolish 3D crystal generator preview and Filter equivalent-path copy",
          "timestamp": "2026-12-08T09:47:13+08:00",
          "tree_id": "3ed140981d1d007220b683efc5cb1af05a4645e1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/cad737923a140302851c1096e99edfad492b675f"
        },
        "date": 1796695315518,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 865901.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1089308.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1109877.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 922401.4,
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
          "id": "1854de1c36a22efa5d8439c3704033d569fc4b9f",
          "message": "Merge pull request #744 from LoveDaisy/goal/cut-release-5-0-0\n\nCut release 5.0.0",
          "timestamp": "2026-12-08T12:42:40+08:00",
          "tree_id": "d953b4c5532107fb444f3574d6fa35ab9b793f00",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1854de1c36a22efa5d8439c3704033d569fc4b9f"
        },
        "date": 1796705443044,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1153831,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1023679.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1160629.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 589640.7,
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
          "id": "3de7d0f33644b30e0144e05a4c4870901d5eb96a",
          "message": "Merge pull request #745 from LoveDaisy/goal/unblock-the-windows-release-import-check\n\nfix(release): recognize MSVC satellite runtime imports",
          "timestamp": "2026-12-08T17:12:12+08:00",
          "tree_id": "8fedffe8d7ef2fd371c0958311475064ce6249b6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3de7d0f33644b30e0144e05a4c4870901d5eb96a"
        },
        "date": 1796721723704,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 838520.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1019259.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 724487.5,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 693592.8,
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
          "id": "6f03efe823bd83bcfd11eb13eaff2cbfb44dfab5",
          "message": "Merge pull request #746 from LoveDaisy/goal/harden-macos-notarization-against-polling-timeou\n\nfix(release): retry transient notarization wait failures",
          "timestamp": "2026-12-08T18:22:52+08:00",
          "tree_id": "f07c909c955e184f31941507313c6dae622e23c8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6f03efe823bd83bcfd11eb13eaff2cbfb44dfab5"
        },
        "date": 1796725844137,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 722690.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1018704.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 844978.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 582558.1,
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
          "id": "00fd6be736e0efaf8ab208e9f62fb56891aee678",
          "message": "Merge pull request #747 from LoveDaisy/goal/keep-dependencies-out-of-the-install-tree\n\nfix(cmake): keep dependency files out of install prefix",
          "timestamp": "2026-12-08T19:18:58+08:00",
          "tree_id": "4f69445e3d909d75c74dd42f33cfcc5cfe08abf1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/00fd6be736e0efaf8ab208e9f62fb56891aee678"
        },
        "date": 1796729197142,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1094741.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1019498,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 656364.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 581149.5,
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
          "id": "200a0430b25f1d1a2c13430a11eeb8d5bd282857",
          "message": "Merge pull request #748 from LoveDaisy/goal/sync-path-inspector-doc-with-independent-main-pi\n\nSync path-inspector doc with independent main-picture layers",
          "timestamp": "2026-12-08T20:28:35+08:00",
          "tree_id": "95f93308fb3799022c023bbc0fef41dca2194332",
          "url": "https://github.com/LoveDaisy/Lumice/commit/200a0430b25f1d1a2c13430a11eeb8d5bd282857"
        },
        "date": 1796733372136,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1058397.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1021209.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1043097.5,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 970152.1,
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
          "id": "9e094ee462c6f0bcda73ac71611ba71ab25f30b5",
          "message": "Merge pull request #750 from LoveDaisy/goal/refactor-2d-caustic-x-junctions-with-two-stage-h\n\nRefactor 2D caustic X-junctions with two-stage Hessian pairing",
          "timestamp": "2026-12-08T22:05:03+08:00",
          "tree_id": "ac2c28a91bf665a6a55a124ccc7d058d80bc6eab",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9e094ee462c6f0bcda73ac71611ba71ab25f30b5"
        },
        "date": 1796739311805,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1231435.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1019192.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 848451.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 913619.1,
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
          "id": "d91932a4b9ed64db188f63947f6767781978cdd6",
          "message": "Merge pull request #751 from LoveDaisy/goal/teach-the-build-ruler-about-slow-cache-hits\n\nTeach the build ruler about slow cache hits",
          "timestamp": "2026-12-08T23:56:40+08:00",
          "tree_id": "6a016fddbd3952e612283f17800952b33a6be16b",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d91932a4b9ed64db188f63947f6767781978cdd6"
        },
        "date": 1796746505885,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 988196,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1019390.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1043088.9,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 910909.3,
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
          "id": "a1032e9d25c9afd96aab2b93eba10dea6fe56c8a",
          "message": "Merge pull request #749 from LoveDaisy/goal/remove-the-unused-tl-expected-dependency\n\nRemove the unused tl-expected dependency",
          "timestamp": "2026-12-09T00:14:13+08:00",
          "tree_id": "ece8e22150cd8b3b0f9af010c1eceefcdbc04905",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a1032e9d25c9afd96aab2b93eba10dea6fe56c8a"
        },
        "date": 1796747031164,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 962861.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1018577.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1110506.2,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 579733.4,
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
          "id": "222ba8591dd089359cf6aa6a29039fb3c28ee912",
          "message": "Merge pull request #752 from LoveDaisy/goal/add-divergent-light-core-math-header-and-bandsum\n\nAdd divergent light core math header and BandSum oracle",
          "timestamp": "2026-12-09T00:41:58+08:00",
          "tree_id": "5cc205c1db8fe80798b61ab0a3b9f6eea087c865",
          "url": "https://github.com/LoveDaisy/Lumice/commit/222ba8591dd089359cf6aa6a29039fb3c28ee912"
        },
        "date": 1796748623045,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 745784.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1019097.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 727133.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 694273.5,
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
          "id": "5627e1ced497301bab75658f1854a8845a8b3f1e",
          "message": "Merge pull request #753 from LoveDaisy/goal/retire-staged-mode-unify-renderappframe-and-add\n\nRetire Staged mode, unify RenderAppFrame, and add gui_unit_test to quick",
          "timestamp": "2026-12-09T03:31:04+08:00",
          "tree_id": "d3517aa21a4a4dc700618e378b393e0556ba3111",
          "url": "https://github.com/LoveDaisy/Lumice/commit/5627e1ced497301bab75658f1854a8845a8b3f1e"
        },
        "date": 1796759257455,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 747121.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1011606.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1073322.6,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V45 96-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 724983.1,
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
          "id": "f455cd741398cd3f71e9b208d6a2fc289ff791cc",
          "message": "Merge pull request #754 from LoveDaisy/goal/add-lamp-schema-lightgeometry-c-api-v500-and-cpu\n\nAdd lamp schema, LightGeometry C API v500, and CPU divergent simulation",
          "timestamp": "2026-12-09T04:08:18+08:00",
          "tree_id": "0aa4dbb6fb6d5bc2d2beccb17da7f7914e8fc06e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f455cd741398cd3f71e9b208d6a2fc289ff791cc"
        },
        "date": 1796761501300,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 987724.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 999784.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 826625.3,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 572215.4,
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
          "id": "d2adcb7d79480ed70cf41734dc666ae71f0b345d",
          "message": "Merge pull request #755 from LoveDaisy/goal/add-render-component-kit-shared-gui-test-harness\n\nAdd Render component kit, shared GUI test harness, and bare-ImGui ratchet",
          "timestamp": "2026-12-09T04:38:08+08:00",
          "tree_id": "e4058849240b8fa045af2a642f1f9b9dfefae461",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d2adcb7d79480ed70cf41734dc666ae71f0b345d"
        },
        "date": 1796762840180,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1126724.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1002486.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 831575.4,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 688066.7,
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
          "id": "e1e1a2b13e7f8d7c6f9cc6fd4f8132764c065396",
          "message": "Merge pull request #756 from LoveDaisy/goal/add-stable-entryid-stableidpool-entryeditorprese\n\nAdd stable EntryId/StableIdPool, EntryEditorPresenter, ActiveEntry Duplicate, and slim entry tests",
          "timestamp": "2026-12-09T09:13:55+08:00",
          "tree_id": "6070fd129821163c518d9432ad550913aae5b263",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e1e1a2b13e7f8d7c6f9cc6fd4f8132764c065396"
        },
        "date": 1796779889196,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 812716.5,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1005329.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 834205.7,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 857111.6,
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
          "id": "0427ad4058d4a56f3978467c68ffdab7d5df08dd",
          "message": "Merge pull request #757 from LoveDaisy/goal/split-oversized-path-inspector-test-to-fit-60s-w\n\nSplit oversized path_inspector test to fit 60s watchdog",
          "timestamp": "2026-12-09T09:58:41+08:00",
          "tree_id": "69e4b8f8d2d553afba12dcab5824f7e6232c2555",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0427ad4058d4a56f3978467c68ffdab7d5df08dd"
        },
        "date": 1796782052837,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 878763.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1002641.6,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1028008.2,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 576815.9,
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
          "id": "4203943b4d18efa398d82d2aef0ca415e0b48865",
          "message": "Merge pull request #759 from LoveDaisy/goal/temporarily-raise-macos-e2e-slow-performance-bud\n\nTemporarily raise macOS e2e-slow-performance budget for slow runners",
          "timestamp": "2026-12-09T12:11:48+08:00",
          "tree_id": "b0e65d13af2f0fac381a6fe4c771a5d4a603de56",
          "url": "https://github.com/LoveDaisy/Lumice/commit/4203943b4d18efa398d82d2aef0ca415e0b48865"
        },
        "date": 1796789971163,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1034089.6,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1003705.7,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1038898,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 580971.3,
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
          "id": "6debf4b4eafaa4ae75834587623a7ec0e23a058d",
          "message": "Merge pull request #758 from LoveDaisy/goal/add-metal-and-cuda-divergent-light-backends-with\n\nAdd Metal and CUDA divergent light backends with parity and E2E tests",
          "timestamp": "2026-12-09T12:29:29+08:00",
          "tree_id": "238697b2bdd8a6e862371a6a4146238fac51bb6f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6debf4b4eafaa4ae75834587623a7ec0e23a058d"
        },
        "date": 1796791326572,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 731051,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1002145.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 885983.7,
            "unit": "rays/sec",
            "extra": "CPU: INTEL(R) XEON(R) PLATINUM 8573C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 697766.9,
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
          "id": "9cf4d6406c6cc96a2d11bda8fcbbeabf186b19db",
          "message": "Merge pull request #760 from LoveDaisy/goal/migrate-edit-modals-and-crystal-cards-to-compone\n\nMigrate edit_modals and crystal cards to components, slim edit/filter GUI tests",
          "timestamp": "2026-12-09T14:02:40+08:00",
          "tree_id": "ff70f3f93739790e527df416d7f36cdac2d810e1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9cf4d6406c6cc96a2d11bda8fcbbeabf186b19db"
        },
        "date": 1796796999224,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 833529.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1004189.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 713788.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 572628.5,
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
          "id": "9e53cc1a889d11f87ac593acf51fdcdbce501aa2",
          "message": "Merge pull request #762 from LoveDaisy/goal/polish-crystal-cards-edit-entry-analyze-list-and\n\nPolish crystal cards, Edit Entry, Analyze list, and Link cues",
          "timestamp": "2026-12-09T18:52:34+08:00",
          "tree_id": "2453c772df752340f091216937c7e4adde40ad15",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9e53cc1a889d11f87ac593acf51fdcdbce501aa2"
        },
        "date": 1796814190419,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1064256.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1074462,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1043102.1,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 570919.4,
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
          "id": "29b1b8469240207ff2e8dc506cef2ec76a7b03b9",
          "message": "Merge pull request #761 from LoveDaisy/goal/soften-ci-duration-gate-slim-slow-tests-harden-l\n\nSoften CI duration gate, slim slow tests, harden Linux apt",
          "timestamp": "2026-12-09T19:07:23+08:00",
          "tree_id": "f90d5a06a4f411a827d56308cec8cdfc7b87e1ea",
          "url": "https://github.com/LoveDaisy/Lumice/commit/29b1b8469240207ff2e8dc506cef2ec76a7b03b9"
        },
        "date": 1796815027969,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 969207.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1002626,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1032561.5,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 720200.5,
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
          "id": "e3a4cff246876b30b8d45baed881894a4c3f3bba",
          "message": "Merge pull request #763 from LoveDaisy/goal/split-file-io-into-headless-presenter-codecs-and\n\nSplit file_io into headless presenter codecs and slim file GUI tests",
          "timestamp": "2026-12-09T19:39:11+08:00",
          "tree_id": "52054819f08eee62e5737d8a249025cb2732372d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e3a4cff246876b30b8d45baed881894a4c3f3bba"
        },
        "date": 1796816529711,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 850929.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 999982.2,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1031188.6,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 697835.4,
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
          "id": "36929305fa380fb0a7078329937bbe2c5bcad93a",
          "message": "Merge pull request #764 from LoveDaisy/goal/extract-colorclasspresenter-migrate-colors-to-dr\n\nExtract ColorClassPresenter, migrate Colors to DrawCardList, slim tests",
          "timestamp": "2026-12-09T21:12:30+08:00",
          "tree_id": "5c8fd989764425bf6e4d015819a87c98cb19c4f9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/36929305fa380fb0a7078329937bbe2c5bcad93a"
        },
        "date": 1796822137928,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1180852.9,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1075579.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1027670.8,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 878482.4,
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
          "id": "842b71b8f1ad20fe394c25a85daeff09e1c416fd",
          "message": "Merge pull request #765 from LoveDaisy/goal/migrate-fieldschema-defaults-summary-and-redesig\n\nMigrate FieldSchema/Defaults/Summary and redesign Spectrum non-modal",
          "timestamp": "2026-12-10T00:28:09+08:00",
          "tree_id": "9ad4dd0b9554ee7fd69e4d73b826c812943a1cc1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/842b71b8f1ad20fe394c25a85daeff09e1c416fd"
        },
        "date": 1796833880251,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 817077.2,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1001027.8,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 710684,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 689115.3,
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
          "id": "d2b6347f0475d5d6e5c80889f345d66c23078d36",
          "message": "Merge pull request #766 from LoveDaisy/goal/extract-rendersessionpresenter-and-fakeengineses\n\nExtract RenderSessionPresenter and FakeEngineSession, slim lifecycle tests",
          "timestamp": "2026-12-10T01:56:47+08:00",
          "tree_id": "ee422c94a9fb8e49aad3447810ab4b3bf028ac4b",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d2b6347f0475d5d6e5c80889f345d66c23078d36"
        },
        "date": 1796839181535,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1097477.1,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1000438.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1033475.7,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 701177,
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
          "id": "f493f32953e83c1c0ef0b5fec4cd5126ba644a1d",
          "message": "Merge pull request #767 from LoveDaisy/goal/unify-armedmode-and-escape-router-promote-render\n\nUnify ArmedMode and Escape router, promote Render views to strict",
          "timestamp": "2026-12-10T03:43:30+08:00",
          "tree_id": "e9b0a9179778557f91fdcbd2e0ddf10eab75f7e2",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f493f32953e83c1c0ef0b5fec4cd5126ba644a1d"
        },
        "date": 1796845615244,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 823938.3,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1001335,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 829496.1,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 690507.4,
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
          "id": "f0a9eb80947383ec476f90a3dde0a98099fcb073",
          "message": "Merge pull request #768 from LoveDaisy/goal/style-native-main-window-titlebar-dark-on-macos\n\nStyle native main-window titlebar dark on macOS and Windows",
          "timestamp": "2026-12-10T09:29:46+08:00",
          "tree_id": "01d6f15f121a2b2dd82bdb2a48bae2f3f95dc317",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f0a9eb80947383ec476f90a3dde0a98099fcb073"
        },
        "date": 1796866409866,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 710050.7,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1000523.5,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1030527.5,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 609203.2,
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
          "id": "3d4ff7bbc27144f27e4a15e2e7106f84964de3c8",
          "message": "Merge pull request #769 from LoveDaisy/goal/polish-cardlist-drag-dimming-and-floating-titleb\n\nPolish CardList drag/dimming and floating titlebars",
          "timestamp": "2026-12-10T10:12:55+08:00",
          "tree_id": "a47ad8c5c43b04d5e18f4c09e03093014923895e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3d4ff7bbc27144f27e4a15e2e7106f84964de3c8"
        },
        "date": 1796869128211,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 1136655.4,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 999916.4,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 716462,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 690537.1,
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
          "id": "7d0fe5cebfd0a318ea04b3325f877567033d189c",
          "message": "Merge pull request #770 from LoveDaisy/goal/use-n-ids-in-analyze-list-and-gate-run-analyze-o\n\nUse #N IDs in Analyze list and gate Run Analyze on clean Run",
          "timestamp": "2026-12-10T11:17:44+08:00",
          "tree_id": "2cb5ec8e42b8fcfd23ef8f3a5279408e62cba47a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/7d0fe5cebfd0a318ea04b3325f877567033d189c"
        },
        "date": 1796872852520,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 890775,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1001967.9,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-N2\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 716506.8,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 7763 64-Core Processor\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 582102,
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
          "id": "9ec2d64a2b5258ac5ad8a352e489f5983c587873",
          "message": "Merge pull request #771 from LoveDaisy/goal/fix-random-skeleton-classification-and-guard-lar\n\nFix Random skeleton classification and guard large-angle blur envelopes",
          "timestamp": "2026-12-10T22:56:31+08:00",
          "tree_id": "7379306c06e2f373ec9cadc657dfde614c94eec3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9ec2d64a2b5258ac5ad8a352e489f5983c587873"
        },
        "date": 1796914773645,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 826873.8,
            "unit": "rays/sec",
            "extra": "CPU: Apple M1 (Virtual)\\nCores: 3"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 1076874.3,
            "unit": "rays/sec",
            "extra": "CPU: Neoverse-V3\\nCores: 4"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 1025400.2,
            "unit": "rays/sec",
            "extra": "CPU: Intel(R) Xeon(R) 6975P-C\\nCores: 4"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 692381.9,
            "unit": "rays/sec",
            "extra": "CPU: AMD EPYC 9V74 80-Core Processor                \\nCores: 4"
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
          "id": "ab73dccde5f9f36162d9599e10b674ec95e2a17a",
          "message": "Merge pull request #653 from LoveDaisy/feat/policy-gate-timebomb-fixture\n\ntest(scripts): decouple tracker policy-gate fixtures from the wall clock",
          "timestamp": "2026-11-26T03:04:35+08:00",
          "tree_id": "4a8e9b71faed5f6dd968776cdd6079439ec02f62",
          "url": "https://github.com/LoveDaisy/Lumice/commit/ab73dccde5f9f36162d9599e10b674ec95e2a17a"
        },
        "date": 1795634565151,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 90.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.4,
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
          "id": "846c30008635ac506d0664114c44b96142b87da4",
          "message": "Merge pull request #651 from LoveDaisy/feat/caustic-marker-declutter\n\nfix(analyze-map): declutter caustic markers with own layer group and pile aggregation",
          "timestamp": "2026-11-26T03:35:17+08:00",
          "tree_id": "d7afd09f3cd1e70dcff66b286135f5160cf3c1c4",
          "url": "https://github.com/LoveDaisy/Lumice/commit/846c30008635ac506d0664114c44b96142b87da4"
        },
        "date": 1795636856700,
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
            "value": 97.9,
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
          "id": "2075f95b8a98f5716d7e6792cb070ecfae282307",
          "message": "Merge pull request #655 from LoveDaisy/feat/raypath-layers-ui\n\nfeat(analyze-map): themed table replaces the bare layer switches",
          "timestamp": "2026-11-26T07:44:03+08:00",
          "tree_id": "c35f36bd1be756dc2a2d06b06323bb86c8b3c330",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2075f95b8a98f5716d7e6792cb070ecfae282307"
        },
        "date": 1795650920674,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 84.7,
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
          "id": "b8fe6c8550932e7aff53ee851f4ba48b9ed93f40",
          "message": "Merge pull request #652 from LoveDaisy/feat/rho-deep-tail-curve\n\nfix(gui): rho curve reads log densities on an independent axis; adopt the interpretive branch",
          "timestamp": "2026-11-26T09:02:03+08:00",
          "tree_id": "22ed15e99f07f7620cb8b9a1a189970bf09e1edf",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b8fe6c8550932e7aff53ee851f4ba48b9ed93f40"
        },
        "date": 1795656448027,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.7,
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
          "id": "6f2d696ad1743bef647f6647b1b87f3bdb7e276d",
          "message": "Merge pull request #658 from LoveDaisy/feat/parry-survey-nonterminal-hang\n\ntest(gui): single-source the survey partial-budget note (Parry survey hang verdict)",
          "timestamp": "2026-11-26T17:24:07+08:00",
          "tree_id": "5db2995bb95caa5a58cf49210337423e630afc4d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6f2d696ad1743bef647f6647b1b87f3bdb7e276d"
        },
        "date": 1795686119487,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 109.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.5,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 97.5,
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
          "id": "ade1b7284b5b65885cc0128475b9945a45d1cf42",
          "message": "Merge pull request #659 from LoveDaisy/feat/arc-recovery-engine\n\nfeat: ordered fold-arc recovery — the caustic cards become drawable, pickable arcs",
          "timestamp": "2026-11-26T23:28:25+08:00",
          "tree_id": "256b9d8575ae467edf24be35717238970dfd46e2",
          "url": "https://github.com/LoveDaisy/Lumice/commit/ade1b7284b5b65885cc0128475b9945a45d1cf42"
        },
        "date": 1795708859020,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 90.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.8,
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
          "id": "69d5e0e8d16b6a7134876bbf120530716abe9acc",
          "message": "Merge pull request #660 from LoveDaisy/goal/add-2d-j-0-caustic-continuation-and-posecurve-in\n\nfeat(analytic): add 2D J=0 caustic continuation and unified PoseCurve",
          "timestamp": "2026-11-27T20:18:13+08:00",
          "tree_id": "92cce1de4d6d2d6168871034b0d63f748257f900",
          "url": "https://github.com/LoveDaisy/Lumice/commit/69d5e0e8d16b6a7134876bbf120530716abe9acc"
        },
        "date": 1795782970954,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 76.7,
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
          "id": "db80d09847e73993c42c92dd86a70188c8154bf8",
          "message": "Merge pull request #661 from LoveDaisy/goal/refactor-caustic-continuation-to-o-1-residual-co\n\nrefactor(analytic): switch caustic continuation to O(1) J_reg contract and split modules",
          "timestamp": "2026-11-28T02:30:54+08:00",
          "tree_id": "7d2b9b61cdb956630a349cb546570bdbeeea9683",
          "url": "https://github.com/LoveDaisy/Lumice/commit/db80d09847e73993c42c92dd86a70188c8154bf8"
        },
        "date": 1795805364615,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 97,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.4,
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
          "id": "6d2a8a79915f62a319ee93debc11f4f69a027dc5",
          "message": "Merge pull request #663 from LoveDaisy/chore/duration-budget-unblock\n\nRaise ctest phase budgets: macOS 560->660, Ubuntu x86_64 360->420 (transitional)",
          "timestamp": "2026-11-28T12:43:40+08:00",
          "tree_id": "0b672b4dc85982dc426c9700348a861ed3cb42c9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6d2a8a79915f62a319ee93debc11f4f69a027dc5"
        },
        "date": 1795842345723,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 98.5,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.7,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.3,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 87.3,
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
          "id": "f6818f15b3c4692f2442f1cc67388528deb0556a",
          "message": "Merge pull request #662 from LoveDaisy/goal/add-pathintrinsic-cached-per-path-intrinsic-obje\n\nAdd PathIntrinsic: cached per-path intrinsic object over verified analytic assets",
          "timestamp": "2026-11-28T13:10:01+08:00",
          "tree_id": "3f13d52cd70cf6532691fe2533e37147bd73f5bb",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f6818f15b3c4692f2442f1cc67388528deb0556a"
        },
        "date": 1795843714738,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 102.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.3,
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
          "id": "45ae9033274b82965bdb6ce727f413a1ee80ac2d",
          "message": "Merge pull request #664 from LoveDaisy/goal/add-axisposedensity-exact-pose-density-for-all-a\n\nAdd AxisPoseDensity: exact pose density for all AxisDistribution types",
          "timestamp": "2026-11-28T13:44:48+08:00",
          "tree_id": "87de178a912fdc0dea12eaf3ddc139b17c8b8606",
          "url": "https://github.com/LoveDaisy/Lumice/commit/45ae9033274b82965bdb6ce727f413a1ee80ac2d"
        },
        "date": 1795845385918,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 104.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.5,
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
          "id": "7522f1f29792ff614c719977648b7540d06fe56d",
          "message": "Merge pull request #665 from LoveDaisy/goal/add-skyblurfield-pose-covariance-pushforward-bri\n\nAdd SkyBlurField: pose-covariance pushforward bridging distribution and skeleton",
          "timestamp": "2026-11-28T14:59:02+08:00",
          "tree_id": "e0da2beaa3fd78cd6344e699f682e3c8f854163f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/7522f1f29792ff614c719977648b7540d06fe56d"
        },
        "date": 1795850391805,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 90.7,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.7,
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
          "id": "f887f0b8e61374964089b72fcd59f1fefebbf864",
          "message": "Merge pull request #666 from LoveDaisy/goal/add-curveprofile-per-node-physical-profile-with\n\nAdd CurveProfile: per-node physical profile with multi-lambda TIR along PoseCurve",
          "timestamp": "2026-11-28T16:08:37+08:00",
          "tree_id": "23bdb5dbe2778cba8771517b6bb25802b5f446ee",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f887f0b8e61374964089b72fcd59f1fefebbf864"
        },
        "date": 1795854309982,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 103.1,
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
          "id": "20e10457911e2268e8dd848f21ea0b623505d2af",
          "message": "Merge pull request #667 from LoveDaisy/goal/analyze\n\n按审计清单整体退役旧 analyze 栈测试",
          "timestamp": "2026-11-28T23:51:10+08:00",
          "tree_id": "5e7e7d826074b3dd37f4d865b750ef2bcd8d1e62",
          "url": "https://github.com/LoveDaisy/Lumice/commit/20e10457911e2268e8dd848f21ea0b623505d2af"
        },
        "date": 1795881512846,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 97,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.4,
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
          "id": "70dda9574544802c694f797db371a6c915332fce",
          "message": "Merge pull request #668 from LoveDaisy/goal/analyze-v2-goal-3a-c\n\nAnalyze v2 Goal 3a：四对象新 C 能力面",
          "timestamp": "2026-11-29T10:41:00+08:00",
          "tree_id": "209c9c5ddbbea7e7ae1370ae142bbee7e501b2c8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/70dda9574544802c694f797db371a6c915332fce"
        },
        "date": 1795920523237,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 96.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.1,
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
          "id": "def32ad4fe97ac4e391acf8b85ccc993bd4f6858",
          "message": "Merge pull request #669 from LoveDaisy/goal/build-test-build-sh-t-test-sh\n\n重构 build/test 脚本边界：build.sh 去 -t，测试权归 test.sh",
          "timestamp": "2026-11-29T13:08:46+08:00",
          "tree_id": "06650fc4f0f14b809043e9e94b9076816887402a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/def32ad4fe97ac4e391acf8b85ccc993bd4f6858"
        },
        "date": 1795929371050,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 98,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.1,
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
          "id": "5e83f5818db40c60a6b4320b9317ea3a6c418c0e",
          "message": "Merge pull request #670 from LoveDaisy/goal/analyze-v2-goal-3b-1-imgui-viewmodel\n\nfeat(analyze): framework-free presenter core (Goal 3b-1)",
          "timestamp": "2026-11-29T13:50:37+08:00",
          "tree_id": "fc0eefbae5cbad0784ab6a1ded4cc855ce0d0097",
          "url": "https://github.com/LoveDaisy/Lumice/commit/5e83f5818db40c60a6b4320b9317ea3a6c418c0e"
        },
        "date": 1795931871664,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 85,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.4,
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
          "id": "f21dee986b67c1e62b74f93eeaacdadbd4be600b",
          "message": "Merge pull request #671 from LoveDaisy/goal/make-retained-frame-preview-texture-test-determi-608e020e\n\nMake retained-frame preview texture test deterministic",
          "timestamp": "2026-11-29T15:24:42+08:00",
          "tree_id": "3126652cfccde5ca492014fb7159f170e22108e3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f21dee986b67c1e62b74f93eeaacdadbd4be600b"
        },
        "date": 1795937762153,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 97.2,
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
          "id": "d2375a3b3d8602ef36671b2f896f9d7b22aa0be9",
          "message": "Merge pull request #672 from LoveDaisy/goal/load-aware-quick-gate-with-mechanical-inconclusi\n\nLoad-aware quick gate with mechanical inconclusive rule",
          "timestamp": "2026-11-29T22:52:41+08:00",
          "tree_id": "58d38b2561d2f642ce34022165be61545e6e78f7",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d2375a3b3d8602ef36671b2f896f9d7b22aa0be9"
        },
        "date": 1795964377334,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 85.8,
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
          "id": "e94f682836edda782e084c8fb392a98336eeedea",
          "message": "Merge pull request #673 from LoveDaisy/goal/correctness-pool-determinization-semantic-audit\n\nCorrectness-pool determinization: semantic audit then per-class fix",
          "timestamp": "2026-11-30T05:04:08+08:00",
          "tree_id": "919246ba6d2ccbbda83b3ccfc09225d55a56b2fe",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e94f682836edda782e084c8fb392a98336eeedea"
        },
        "date": 1795987170200,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 97.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97,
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
          "id": "3045e0903c9e417b0783698ebbee4cb8905e5bf5",
          "message": "Merge pull request #674 from LoveDaisy/goal/gui-spec\n\ndocs(gui): shared GUI controls design and bare-ImGui adoption spec",
          "timestamp": "2026-11-30T15:01:34+08:00",
          "tree_id": "0ba9db2ee579c181c0e43a4f13928e6cb19aea0c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3045e0903c9e417b0783698ebbee4cb8905e5bf5"
        },
        "date": 1796022556912,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 91.5,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 100.2,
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
          "id": "193533a3b638d3ad08a2bdb37c6c8ad74546ad9c",
          "message": "Merge pull request #675 from LoveDaisy/goal/analyze-v2-3b-2-d-p-presenter\n\nAnalyze v2 3b-2：D_P 临界点地形 + presenter 六项能力义务",
          "timestamp": "2026-11-30T16:27:54+08:00",
          "tree_id": "ac85c6e2b76266c99a9e5f9318c6426ef0b7fc00",
          "url": "https://github.com/LoveDaisy/Lumice/commit/193533a3b638d3ad08a2bdb37c6c8ad74546ad9c"
        },
        "date": 1796027753373,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 86.2,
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
          "id": "004d7691417a1fd31efd4314a9b8cd08b89da543",
          "message": "Merge pull request #680 from LoveDaisy/goal/analyze-v2-3c-1-bandsum-v2-axisposedensity-analy\n\nAnalyze v2 3c-1:BandSum 接入 v2 AxisPoseDensity(analytic 适配 + lumice_analyze.h C 面 + presenter 薄封装)",
          "timestamp": "2026-12-01T23:12:15+08:00",
          "tree_id": "c5531026216664cd9370c75816f64afbca9891c6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/004d7691417a1fd31efd4314a9b8cd08b89da543"
        },
        "date": 1796138469022,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 98.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98,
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
          "id": "7f5aaff5408ebd5454815117dba80082a963f391",
          "message": "Merge pull request #681 from LoveDaisy/goal/analyze-v2-3c-2-gui-imgui-analyze\n\nfeat(gui): add shared interaction components and bare-ImGui gate",
          "timestamp": "2026-12-02T03:08:23+08:00",
          "tree_id": "016a0e08731dac3739fe9e968059e4518f6caf87",
          "url": "https://github.com/LoveDaisy/Lumice/commit/7f5aaff5408ebd5454815117dba80082a963f391"
        },
        "date": 1796152711178,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 92.2,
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
          "id": "4d7da5945d11869c3fbcb46e290a226924d54d69",
          "message": "Merge pull request #682 from LoveDaisy/goal/analyze-v2-3c-3-path-inspector-analyzeruntime-wi\n\nAnalyze v2 3c-3:Path Inspector 纯增量(AnalyzeRuntime + 首波四无状态视图 + Wide/Compact 双布局)",
          "timestamp": "2026-12-02T07:08:37+08:00",
          "tree_id": "9c178b7688cb4ecc50630c1bffecae0ee7fc1986",
          "url": "https://github.com/LoveDaisy/Lumice/commit/4d7da5945d11869c3fbcb46e290a226924d54d69"
        },
        "date": 1796167126836,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 84.4,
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
          "id": "c1453022b574e8089c05a0be9ebcb799e91d5c47",
          "message": "Merge pull request #683 from LoveDaisy/goal/quick\n\nquick 闸零等窗:正确性层移除负载窗口机制",
          "timestamp": "2026-12-02T08:18:22+08:00",
          "tree_id": "3112dbba6c67862e74c85f233adf261eff0e3452",
          "url": "https://github.com/LoveDaisy/Lumice/commit/c1453022b574e8089c05a0be9ebcb799e91d5c47"
        },
        "date": 1796171179397,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 78.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.8,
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
          "id": "fe8bb619a75178eb9d4a8cfc8d836c3dca6f06a7",
          "message": "Merge pull request #684 from LoveDaisy/goal/port-locked-e2e-python-environment-to-main\n\nPort locked e2e Python environment to main",
          "timestamp": "2026-12-02T09:12:42+08:00",
          "tree_id": "264d02cdf265e34b635d7eba2b801a64f5ab5783",
          "url": "https://github.com/LoveDaisy/Lumice/commit/fe8bb619a75178eb9d4a8cfc8d836c3dca6f06a7"
        },
        "date": 1796174457059,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 96.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.8,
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
          "id": "9345c55f068a5c490b07356c211fbe1789f6446f",
          "message": "Merge pull request #685 from LoveDaisy/goal/quick-closing-build-gui-ci-gui\n\ntest: close locally with a complete parallel GUI pool",
          "timestamp": "2026-12-02T10:06:25+08:00",
          "tree_id": "04c64e9639024205cf619a6dde9e2946c38dd743",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9345c55f068a5c490b07356c211fbe1789f6446f"
        },
        "date": 1796177652106,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 90.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.1,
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
          "id": "9a79855655770e6122de25e61bcf5ff0086a27a0",
          "message": "Merge pull request #686 from LoveDaisy/goal/analyze-v2-3c-4-analyze-gui-23k\n\nfeat(analyze): switch workspace to v2 base and retire the old Analyze GUI",
          "timestamp": "2026-12-02T12:04:14+08:00",
          "tree_id": "03adbac0c1cdf7466d2b11b00eda4d9b56ab9390",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9a79855655770e6122de25e61bcf5ff0086a27a0"
        },
        "date": 1796185214580,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 103.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.5,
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
          "id": "94303ce87b9b78f9a2c39aedab15fb1919a481e5",
          "message": "Merge pull request #687 from LoveDaisy/goal/harden-test-environment-spaced-paths-cmake-pytes\n\nHarden test environment: spaced paths, CMake pytest, composite OOM",
          "timestamp": "2026-12-02T15:37:37+08:00",
          "tree_id": "f65633a6e86f191179a6d5f247603cdf292b9dca",
          "url": "https://github.com/LoveDaisy/Lumice/commit/94303ce87b9b78f9a2c39aedab15fb1919a481e5"
        },
        "date": 1796197470308,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 98.8,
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
          "id": "5baf4646d69c0bfe0f5295e874466992ede84560",
          "message": "Merge pull request #688 from LoveDaisy/goal/retire-legacy-raypath-stack-c-api-cli-and-obsole\n\nRetire legacy raypath stack, C API, CLI, and obsolete tests",
          "timestamp": "2026-12-02T18:38:33+08:00",
          "tree_id": "b4350b294f079fb6efa5900c70570b730e895609",
          "url": "https://github.com/LoveDaisy/Lumice/commit/5baf4646d69c0bfe0f5295e874466992ede84560"
        },
        "date": 1796208844602,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 101.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.5,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 96.2,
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
          "id": "499b5d08ccbc4981fe24a5abc7d727675814b41c",
          "message": "Merge pull request #689 from LoveDaisy/goal/restore-analyze-3-column-layout-main-camera-gest\n\nRestore Analyze 3-column layout, main camera gestures, and shared 3D orbit",
          "timestamp": "2026-12-03T00:02:19+08:00",
          "tree_id": "cc4bef361d52016146cec455662926ddc1b1322e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/499b5d08ccbc4981fe24a5abc7d727675814b41c"
        },
        "date": 1796228039606,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 86.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.2,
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
          "id": "515c7a70cae633f099a6ecc442bf68dd681cb2fb",
          "message": "Merge pull request #690 from LoveDaisy/goal/fuse-analyze-sky-map-into-main-picture-with-asyn\n\nFuse Analyze Sky Map into main picture with async cache",
          "timestamp": "2026-12-03T03:12:17+08:00",
          "tree_id": "e474bbf0464ac5b44c9a3261e2cc73fcdef47330",
          "url": "https://github.com/LoveDaisy/Lumice/commit/515c7a70cae633f099a6ecc442bf68dd681cb2fb"
        },
        "date": 1796239522764,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 89.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.5,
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
          "id": "b550e4ad4f4280c9efd14443f1b27c2a15af60ef",
          "message": "Merge pull request #695 from LoveDaisy/goal/redesign-path-inspector-with-red-layout-1d-curve\n\nRedesign Path Inspector with red layout, 1D curve, and 3D crystal frames",
          "timestamp": "2026-12-03T04:14:10+08:00",
          "tree_id": "055aa3d180a526bf55daac41a4bb52e15a2ee4a6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b550e4ad4f4280c9efd14443f1b27c2a15af60ef"
        },
        "date": 1796242893741,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 76.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.4,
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
          "id": "e4efb2f0d19d1c9c17723947960b0be385b58805",
          "message": "Merge pull request #696 from LoveDaisy/goal/implement-interactive-3d-u-sphere-globe-in-path\n\nImplement interactive 3D u-Sphere Globe in Path Inspector",
          "timestamp": "2026-12-03T05:02:37+08:00",
          "tree_id": "45a1bd33391eeba6852e15bcfe3e5af4abcc003a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e4efb2f0d19d1c9c17723947960b0be385b58805"
        },
        "date": 1796246072270,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 91.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 95.8,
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
          "id": "f2b546988b767b2a6739333f328d26dc27fd2ca1",
          "message": "Merge pull request #697 from LoveDaisy/goal/fix-analyze-direction-signs-and-wire-p-b-d-symme\n\nFix Analyze direction signs and wire P/B/D symmetry expansion",
          "timestamp": "2026-12-03T12:40:14+08:00",
          "tree_id": "34c61bbd9f149c8bc62b408bf017698f9c25ddb5",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f2b546988b767b2a6739333f328d26dc27fd2ca1"
        },
        "date": 1796273636900,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 91.5,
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
          "id": "8dd5f3872ac538f33e0baaf999137ade2fa926ab",
          "message": "Merge pull request #699 from LoveDaisy/goal/unify-render-analyze-3-column-shell-and-polish-a\n\nUnify Render/Analyze 3-column shell and polish Analyze main workspace",
          "timestamp": "2026-12-03T13:57:11+08:00",
          "tree_id": "a390e318fcc32a7814b165ca80975bccbe566904",
          "url": "https://github.com/LoveDaisy/Lumice/commit/8dd5f3872ac538f33e0baaf999137ade2fa926ab"
        },
        "date": 1796277991666,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 93.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 100.5,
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
          "id": "391efd0ef052efe39fe5afe7b514131aea69d726",
          "message": "Merge pull request #701 from LoveDaisy/goal/polish-path-inspector-views-vertical-rho-legend\n\nPolish Path Inspector views: vertical rho legend, X-Ray crystal, u-Sphere overlays",
          "timestamp": "2026-12-03T15:28:29+08:00",
          "tree_id": "81dd2099880bf916f4431b5e57193e3221e0abd9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/391efd0ef052efe39fe5afe7b514131aea69d726"
        },
        "date": 1796283876526,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 91.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.3,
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
          "id": "85180b682413229b5c8cfbc3c133573f0f948427",
          "message": "Merge pull request #702 from LoveDaisy/goal/upgrade-bandsum-to-dual-fisheye-grid-smooth-deco\n\nUpgrade BandSum to dual-fisheye grid, smooth decoupled bandwidth, and CPU multithreading",
          "timestamp": "2026-12-03T22:34:54+08:00",
          "tree_id": "db0597bc08cae43761940fa7290e4bff7ca976f0",
          "url": "https://github.com/LoveDaisy/Lumice/commit/85180b682413229b5c8cfbc3c133573f0f948427"
        },
        "date": 1796309385753,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 96.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97,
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
          "id": "4042a92e03f0ebc831654d2a1f6b3ad00295c614",
          "message": "Merge pull request #703 from LoveDaisy/goal/redesign-analyze-main-workspace-flow-unified-can\n\nRedesign Analyze main workspace flow, unified canvas layers, and visualization palette",
          "timestamp": "2026-12-03T23:57:24+08:00",
          "tree_id": "f6b185e1e4f12b087eba7926f4274df775de32f3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/4042a92e03f0ebc831654d2a1f6b3ad00295c614"
        },
        "date": 1796314435401,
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
            "value": 98.4,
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
          "id": "947e728042884c101e483edb560791062d714f7f",
          "message": "Merge pull request #704 from LoveDaisy/goal/redesign-path-inspector-arc-fiber-context-flow-a\n\nRedesign Path Inspector Arc/Fiber context flow and polish 3D Crystal and u-Sphere panes",
          "timestamp": "2026-12-04T01:26:28+08:00",
          "tree_id": "1bf5383fa8abf59b6b0aeb3db69b15d034d62309",
          "url": "https://github.com/LoveDaisy/Lumice/commit/947e728042884c101e483edb560791062d714f7f"
        },
        "date": 1796319747569,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 85.9,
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
          "id": "b830a768b5b70951476d63306263a2fcaeb99293",
          "message": "Merge pull request #705 from LoveDaisy/goal/smooth-collapsed-rank-1-fiber-tracking-in-causti\n\nSmooth collapsed rank-1 fiber tracking in caustic continuation (eliminate 3-1-6 jagged artifacts)",
          "timestamp": "2026-12-04T03:19:35+08:00",
          "tree_id": "029295a197a66e2cbd18ab2c15ce02b5f011e72e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b830a768b5b70951476d63306263a2fcaeb99293"
        },
        "date": 1796326178557,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 86.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.8,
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
          "id": "636216cf59475b737a92dc1489ca91ad6aa83086",
          "message": "Merge pull request #707 from LoveDaisy/goal/refactor-collapsed-rank-1-curves-to-base-space-f\n\nRefactor collapsed rank-1 curves to base-space fiber integration and dominant witness",
          "timestamp": "2026-12-04T16:39:08+08:00",
          "tree_id": "0ac7e142ce9965008ab90b91283b61d66783efa4",
          "url": "https://github.com/LoveDaisy/Lumice/commit/636216cf59475b737a92dc1489ca91ad6aa83086"
        },
        "date": 1796374038184,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 93.8,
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
            "value": 92.3,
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
          "id": "d537802d0114bcfca15f113ac16090b069c55e40",
          "message": "Merge pull request #706 from LoveDaisy/goal/fix-inspector-fiber-focus-handoff-profile-labels\n\nFix Inspector Fiber focus handoff, profile labels, and direct sky-point states",
          "timestamp": "2026-12-04T16:54:48+08:00",
          "tree_id": "dd67ca5e1e8d4202c1b3fb2568119ab8b7ffed5e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d537802d0114bcfca15f113ac16090b069c55e40"
        },
        "date": 1796374848809,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 102.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 96.8,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.6,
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
          "id": "e242faeed6e94eadc55e5641416d1da33c4c2d0c",
          "message": "Merge pull request #708 from LoveDaisy/goal/add-multi-wavelength-along-curve-tir-root-findin\n\nfeat(analyze): spectral TIR events and collapsed fiber integrals",
          "timestamp": "2026-12-04T19:25:33+08:00",
          "tree_id": "05db90aca957cda8387ca10f779cce50090f5b34",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e242faeed6e94eadc55e5641416d1da33c4c2d0c"
        },
        "date": 1796384321939,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 90.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.3,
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
          "id": "8384ac2f0f6d86282b32448fb20b612c5d34c9bd",
          "message": "Merge pull request #709 from LoveDaisy/goal/expose-collapsed-arc-fibration-witness-crystal-a\n\nExpose collapsed-arc fibration, witness crystal, and Q^2 fiber in Path Inspector",
          "timestamp": "2026-12-04T20:55:35+08:00",
          "tree_id": "3c5c8d046f61c8bc585bb5238db436650f046e5d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/8384ac2f0f6d86282b32448fb20b612c5d34c9bd"
        },
        "date": 1796389664054,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 88.7,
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
          "id": "d0979a15a777475d73e128acaaee8b1fbb8e758a",
          "message": "Merge pull request #710 from LoveDaisy/goal/link-spectral-profiles-and-multi-wavelength-crit\n\nfeat(inspector): link spectral profiles and critical events",
          "timestamp": "2026-12-04T23:36:14+08:00",
          "tree_id": "dc9ade57b29055ed6329569eb691da7ba30f6e4a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d0979a15a777475d73e128acaaee8b1fbb8e758a"
        },
        "date": 1796399333898,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 84.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.6,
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
          "id": "33d1e7cdb88998b130d7a4c22c087e4146b130cd",
          "message": "Merge pull request #715 from LoveDaisy/goal/document-2d-non-caustic-bright-ribbons-in-doc-an\n\nDocument 2D non-caustic bright ribbons in doc/analytic",
          "timestamp": "2026-12-05T11:13:08+08:00",
          "tree_id": "bd9f9ece609a6c804a81a64fdae2c3db0c7b2d28",
          "url": "https://github.com/LoveDaisy/Lumice/commit/33d1e7cdb88998b130d7a4c22c087e4146b130cd"
        },
        "date": 1796440928315,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 103.1,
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
          "id": "f172d222f2202d345e9c5e06276a8a55c07b7cf3",
          "message": "Merge pull request #716 from LoveDaisy/goal/polish-analyze-main-workspace-ux-dropdowns-toolt\n\nPolish Analyze main workspace UX, dropdowns, tooltips, and busy feedback",
          "timestamp": "2026-12-05T12:45:19+08:00",
          "tree_id": "4223098faf16409177de1fe0951f5bfe3aee87d2",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f172d222f2202d345e9c5e06276a8a55c07b7cf3"
        },
        "date": 1796446863901,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 91.8,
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
            "value": 95.1,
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
          "id": "e0a408e616b7ab4cec3be8b0cbc1870fe294cfd6",
          "message": "Merge pull request #718 from LoveDaisy/goal/add-inspector-bottom-status-bar-and-u-sphere-sky\n\nAdd Inspector status footer and synchronized Sky Map pane",
          "timestamp": "2026-12-05T14:35:28+08:00",
          "tree_id": "7c17dbf52f06d75c0ff9464f8d8c0a4d9bdc5bf7",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e0a408e616b7ab4cec3be8b0cbc1870fe294cfd6"
        },
        "date": 1796453093677,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 117.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.2,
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
          "id": "5404d0c710fa59f078598c5b2f836df96042c891",
          "message": "Merge pull request #717 from LoveDaisy/goal/optimize-collapsed-rank-1-fibration-and-lazy-fib\n\nOptimize collapsed rank-1 fibration and lazy fiber samples",
          "timestamp": "2026-12-05T17:13:48+08:00",
          "tree_id": "b5ba91e03a5778e78e476e0234af0256339b0a6d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/5404d0c710fa59f078598c5b2f836df96042c891"
        },
        "date": 1796462478848,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 98.8,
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
          "id": "b1594ebffc4cfab857e375949cc95e1995a7aa89",
          "message": "Merge pull request #719 from LoveDaisy/goal/add-1d-jacobian-collapsed-area-decomposition-and\n\nAdd 1D Jacobian, collapsed area decomposition, and fiber reachability diagnostics (ABI v475)",
          "timestamp": "2026-12-05T19:14:24+08:00",
          "tree_id": "95c56b221b32fe1d6a06a8af8a1c1ac5c58a7282",
          "url": "https://github.com/LoveDaisy/Lumice/commit/b1594ebffc4cfab857e375949cc95e1995a7aa89"
        },
        "date": 1796470126457,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 93.3,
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
          "id": "6aab531871eb9cca2ccf37f584b70bc2b5f16ab9",
          "message": "Merge pull request #720 from LoveDaisy/goal/redesign-inspector-profile-plot-with-unified-log\n\nUnify Inspector profile factors, log axes and Fiber diagnostics",
          "timestamp": "2026-12-05T21:07:45+08:00",
          "tree_id": "8c1d36671d138c9f5b4deb4d8f8b46966be63c40",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6aab531871eb9cca2ccf37f584b70bc2b5f16ab9"
        },
        "date": 1796476749624,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 102.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.4,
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
          "id": "6ef5e435b456a1858e5e1a5b817073722ace1257",
          "message": "Merge pull request #721 from LoveDaisy/goal/add-priority-queue-curve-refinement-engine-and-a\n\nRefine analytic arc curves worst-first and insert structural events",
          "timestamp": "2026-12-05T22:08:47+08:00",
          "tree_id": "52ccd5842c2871c95f8887b7b49464501a27c02e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6ef5e435b456a1858e5e1a5b817073722ace1257"
        },
        "date": 1796480187071,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 91.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.7,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.9,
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
          "id": "163b58e2b070afd0ae264b8e1df443b1beb5524c",
          "message": "Merge pull request #722 from LoveDaisy/goal/add-3d-so-3-fiber-corridor-splitting-and-geodesi\n\nfeat(analytic): refine SO(3) sky-fiber profiles and physical cutoffs",
          "timestamp": "2026-12-06T00:17:14+08:00",
          "tree_id": "7df4cc5318c954aea95f84d5c8ca2628aa764311",
          "url": "https://github.com/LoveDaisy/Lumice/commit/163b58e2b070afd0ae264b8e1df443b1beb5524c"
        },
        "date": 1796487859632,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 87.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.5,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.8,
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
          "id": "88d5e7093560a63980e3947cc7d4fb62d99f7ef1",
          "message": "Merge pull request #724 from LoveDaisy/goal/fix-scanfiber-quadrature-error-gating-to-elimina\n\nBound collapsed-fiber spectral quadrature error and split TIR corners",
          "timestamp": "2026-12-06T06:49:07+08:00",
          "tree_id": "5a2bbe0c855cc18747b710e1b1721e6cb3bca0ce",
          "url": "https://github.com/LoveDaisy/Lumice/commit/88d5e7093560a63980e3947cc7d4fb62d99f7ef1"
        },
        "date": 1796511281450,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 91.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 95.1,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 95.5,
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
          "id": "ee59296a4aca7229560c756d01e2896a4cf5a276",
          "message": "Merge pull request #723 from LoveDaisy/goal/unify-analyze-gui-controls-default-inspector-sky\n\nUnify Analyze controls and decouple TIR overlays",
          "timestamp": "2026-12-06T07:19:21+08:00",
          "tree_id": "3b59c923722e4517c8dd5291b9a09db300bf3cbc",
          "url": "https://github.com/LoveDaisy/Lumice/commit/ee59296a4aca7229560c756d01e2896a4cf5a276"
        },
        "date": 1796513202902,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 109.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.3,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 93.9,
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
          "id": "2d4350db599031d7bc5a05f9ef369b3ce96ca50f",
          "message": "Merge pull request #725 from LoveDaisy/goal/cross-and-stitch-nondegenerate-transverse-x-junc\n\nCross and stitch nondegenerate transverse X-junctions in 2D caustic continuation",
          "timestamp": "2026-12-06T10:47:58+08:00",
          "tree_id": "49e17bdd5ca1d0e50eeca3f1c11b9a145dd3ec70",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2d4350db599031d7bc5a05f9ef369b3ce96ca50f"
        },
        "date": 1796525687906,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 88.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.2,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 95.8,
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
          "id": "72642cfaa135bf386c7792388e1205a23ca02e81",
          "message": "Merge pull request #726 from LoveDaisy/goal/fix-point-image-fold-noise-stitch-open-fiber-arc\n\nFix point-image profiles and open fiber continuity",
          "timestamp": "2026-12-06T13:28:24+08:00",
          "tree_id": "0c826b24dd89c6b8832a5ef2563ff6439d8c45d6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/72642cfaa135bf386c7792388e1205a23ca02e81"
        },
        "date": 1796535773361,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 106,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 95.1,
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
          "id": "72691808ac6bc28f3ebd9cfd2559e6c9c0332f44",
          "message": "Merge pull request #727 from LoveDaisy/goal/purify-collapsed-tir-events-and-add-native-chira\n\nfix(analyze): purify collapsed TIR events and reuse native chiral mirrors",
          "timestamp": "2026-12-06T16:56:34+08:00",
          "tree_id": "3f5673690bc36f1726b0543fbc3f78701faf734b",
          "url": "https://github.com/LoveDaisy/Lumice/commit/72691808ac6bc28f3ebd9cfd2559e6c9c0332f44"
        },
        "date": 1796548446942,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 97.1,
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
            "value": 90.4,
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
          "id": "1912866b3d5c97ac9ee57b8f2a63abc5b8f404ae",
          "message": "Merge pull request #728 from LoveDaisy/goal/add-density-aware-curve-refinement-across-all-cu\n\nAdd density-aware curve refinement across all curve kinds and fit Q^2 fiber x-axis",
          "timestamp": "2026-12-06T18:18:38+08:00",
          "tree_id": "b0886f1bb1db04315f9d5a361e95aa1c3e84601a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1912866b3d5c97ac9ee57b8f2a63abc5b8f404ae"
        },
        "date": 1796553034899,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 101,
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
            "value": 97.2,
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
          "id": "a21c1911893558c27d4e3002f71821fd85b12bfd",
          "message": "Merge pull request #729 from LoveDaisy/goal/lumice-tasuke-goal\n\nLumice 发版文档改述为 Tasuke Goal",
          "timestamp": "2026-12-07T17:57:42+08:00",
          "tree_id": "09009db4a5c723cef831cfc6c80e105721164c71",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a21c1911893558c27d4e3002f71821fd85b12bfd"
        },
        "date": 1796637928866,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 77,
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
            "value": 96.1,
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
          "id": "c81fefa77ac32c272ace891e52658781cc2c9fe1",
          "message": "Merge pull request #730 from LoveDaisy/goal/use-destructive-stop-button-tone-across-analyze\n\nfix(gui): unify Analyze Stop actions with destructive tone",
          "timestamp": "2026-12-07T19:06:36+08:00",
          "tree_id": "2b759e4e54efecaf5844245a511bf271fdd27c2d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/c81fefa77ac32c272ace891e52658781cc2c9fe1"
        },
        "date": 1796642049162,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 97,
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
            "value": 94.6,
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
          "id": "ff36c8bee359cfb60cb25ef851bcb0a6793295af",
          "message": "Merge pull request #732 from LoveDaisy/goal/fix-lowitz-2pi-zenith-1d-boundary-poles-and-graz\n\nfix(analyze): complete Lowitz torus and remove grazing singularities",
          "timestamp": "2026-12-07T20:09:17+08:00",
          "tree_id": "8b28ced94e2b2c920c338e2f814d0a9a3439a6c4",
          "url": "https://github.com/LoveDaisy/Lumice/commit/ff36c8bee359cfb60cb25ef851bcb0a6793295af"
        },
        "date": 1796645857181,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 89.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.5,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.7,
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
          "id": "4cff413e9e0cea9811cbf7c5a147a691edfc820c",
          "message": "Merge pull request #731 from LoveDaisy/goal/polish-inspector-profile-axis-poles-loop-centeri\n\nfix(inspector): adaptive profile axes, pole rendering and centered loops",
          "timestamp": "2026-12-07T20:39:35+08:00",
          "tree_id": "4c0332a45cee3aa68883933b24ab809212a45408",
          "url": "https://github.com/LoveDaisy/Lumice/commit/4cff413e9e0cea9811cbf7c5a147a691edfc820c"
        },
        "date": 1796648083668,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 98.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.1,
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
          "id": "2a45f7e2dc517f18e70eea315ea6141131e76675",
          "message": "Merge pull request #733 from LoveDaisy/goal/add-live-raypath-list-filtering-and-polish-analy\n\nfeat(gui): live-filter raypaths and clarify Analyze interactions",
          "timestamp": "2026-12-07T22:17:46+08:00",
          "tree_id": "3c58295411409aac27d1aeddcd598f54976696c4",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2a45f7e2dc517f18e70eea315ea6141131e76675"
        },
        "date": 1796653584232,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 80.5,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.2,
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
          "id": "2d2d03b4c1ec4e8b2670ff053e09e92378fc026c",
          "message": "Merge pull request #734 from LoveDaisy/goal/promote-analyze-v2-mathematical-theory-and-roadm\n\nPromote Analyze v2 mathematical theory and roadmap to formal docs",
          "timestamp": "2026-12-07T23:16:42+08:00",
          "tree_id": "24488bb360bcb525c99905de128cfb74db06b990",
          "url": "https://github.com/LoveDaisy/Lumice/commit/2d2d03b4c1ec4e8b2670ff053e09e92378fc026c"
        },
        "date": 1796657110134,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 91.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.4,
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
          "id": "26eaae9d171a79965ac46f54a894d1dac7e2b7c1",
          "message": "Merge pull request #735 from LoveDaisy/goal/gate-preview-right-drag-roll-on-globe-and-backfi\n\nGate preview right-drag roll on Globe and backfill 4.7.8 CHANGELOG",
          "timestamp": "2026-12-08T01:23:49+08:00",
          "tree_id": "c3304570d56e7aca67c089601e121814cacbb9a9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/26eaae9d171a79965ac46f54a894d1dac7e2b7c1"
        },
        "date": 1796664714925,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 92.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.7,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 97.4,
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
          "id": "299b1b4c2e4539f8287ef9990bc5be5ee7d1f381",
          "message": "Merge pull request #736 from LoveDaisy/goal/redesign-edit-entry-crystal-preview-with-3d-eule\n\nRedesign Edit Entry crystal preview with 3D Euler generator portrait",
          "timestamp": "2026-12-08T01:51:33+08:00",
          "tree_id": "75ef0a67fa9cfd082d3b7f114a3dd93ceca6983c",
          "url": "https://github.com/LoveDaisy/Lumice/commit/299b1b4c2e4539f8287ef9990bc5be5ee7d1f381"
        },
        "date": 1796666768177,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 90,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.5,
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
          "id": "77bb8593baa3124957af7866105fa30f9e582215",
          "message": "Merge pull request #737 from LoveDaisy/goal/add-o-3-equivalent-raypath-theory-doc-core-engin\n\nAdd O(3) equivalent-raypath theory doc, core engine, and C API v478",
          "timestamp": "2026-12-08T02:23:15+08:00",
          "tree_id": "60a3eb20924ceea930a2437984ec463767e53e24",
          "url": "https://github.com/LoveDaisy/Lumice/commit/77bb8593baa3124957af7866105fa30f9e582215"
        },
        "date": 1796669521780,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 94.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.6,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.6,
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
          "id": "d05aee88564ddaaced3fa984b5a9d76f8ea3b168",
          "message": "Merge pull request #742 from LoveDaisy/goal/add-filter-equivalent-path-chip-clusters-reverse\n\nAdd Filter equivalent-path Chip clusters, reverse shortcut, and v7 .lmc read compat",
          "timestamp": "2026-12-08T03:50:04+08:00",
          "tree_id": "aa858cfacf6ed743d0d2fa4aa0e2070ccde96bec",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d05aee88564ddaaced3fa984b5a9d76f8ea3b168"
        },
        "date": 1796673439566,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 104.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.1,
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
          "id": "cad737923a140302851c1096e99edfad492b675f",
          "message": "Merge pull request #743 from LoveDaisy/goal/polish-3d-crystal-generator-preview-and-filter-e\n\nPolish 3D crystal generator preview and Filter equivalent-path copy",
          "timestamp": "2026-12-08T09:47:13+08:00",
          "tree_id": "3ed140981d1d007220b683efc5cb1af05a4645e1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/cad737923a140302851c1096e99edfad492b675f"
        },
        "date": 1796695317499,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 89.5,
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
          "id": "1854de1c36a22efa5d8439c3704033d569fc4b9f",
          "message": "Merge pull request #744 from LoveDaisy/goal/cut-release-5-0-0\n\nCut release 5.0.0",
          "timestamp": "2026-12-08T12:42:40+08:00",
          "tree_id": "d953b4c5532107fb444f3574d6fa35ab9b793f00",
          "url": "https://github.com/LoveDaisy/Lumice/commit/1854de1c36a22efa5d8439c3704033d569fc4b9f"
        },
        "date": 1796705445423,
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
            "value": 99.7,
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
          "id": "3de7d0f33644b30e0144e05a4c4870901d5eb96a",
          "message": "Merge pull request #745 from LoveDaisy/goal/unblock-the-windows-release-import-check\n\nfix(release): recognize MSVC satellite runtime imports",
          "timestamp": "2026-12-08T17:12:12+08:00",
          "tree_id": "8fedffe8d7ef2fd371c0958311475064ce6249b6",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3de7d0f33644b30e0144e05a4c4870901d5eb96a"
        },
        "date": 1796721726083,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 89.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.9,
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
          "id": "6f03efe823bd83bcfd11eb13eaff2cbfb44dfab5",
          "message": "Merge pull request #746 from LoveDaisy/goal/harden-macos-notarization-against-polling-timeou\n\nfix(release): retry transient notarization wait failures",
          "timestamp": "2026-12-08T18:22:52+08:00",
          "tree_id": "f07c909c955e184f31941507313c6dae622e23c8",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6f03efe823bd83bcfd11eb13eaff2cbfb44dfab5"
        },
        "date": 1796725846422,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 83.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.4,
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
          "id": "00fd6be736e0efaf8ab208e9f62fb56891aee678",
          "message": "Merge pull request #747 from LoveDaisy/goal/keep-dependencies-out-of-the-install-tree\n\nfix(cmake): keep dependency files out of install prefix",
          "timestamp": "2026-12-08T19:18:58+08:00",
          "tree_id": "4f69445e3d909d75c74dd42f33cfcc5cfe08abf1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/00fd6be736e0efaf8ab208e9f62fb56891aee678"
        },
        "date": 1796729199606,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 94.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.1,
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
          "id": "200a0430b25f1d1a2c13430a11eeb8d5bd282857",
          "message": "Merge pull request #748 from LoveDaisy/goal/sync-path-inspector-doc-with-independent-main-pi\n\nSync path-inspector doc with independent main-picture layers",
          "timestamp": "2026-12-08T20:28:35+08:00",
          "tree_id": "95f93308fb3799022c023bbc0fef41dca2194332",
          "url": "https://github.com/LoveDaisy/Lumice/commit/200a0430b25f1d1a2c13430a11eeb8d5bd282857"
        },
        "date": 1796733374817,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 102.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.9,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 96.1,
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
          "id": "9e094ee462c6f0bcda73ac71611ba71ab25f30b5",
          "message": "Merge pull request #750 from LoveDaisy/goal/refactor-2d-caustic-x-junctions-with-two-stage-h\n\nRefactor 2D caustic X-junctions with two-stage Hessian pairing",
          "timestamp": "2026-12-08T22:05:03+08:00",
          "tree_id": "ac2c28a91bf665a6a55a124ccc7d058d80bc6eab",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9e094ee462c6f0bcda73ac71611ba71ab25f30b5"
        },
        "date": 1796739315506,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 91.5,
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
          "id": "d91932a4b9ed64db188f63947f6767781978cdd6",
          "message": "Merge pull request #751 from LoveDaisy/goal/teach-the-build-ruler-about-slow-cache-hits\n\nTeach the build ruler about slow cache hits",
          "timestamp": "2026-12-08T23:56:40+08:00",
          "tree_id": "6a016fddbd3952e612283f17800952b33a6be16b",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d91932a4b9ed64db188f63947f6767781978cdd6"
        },
        "date": 1796746508773,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 89.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.6,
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
          "id": "a1032e9d25c9afd96aab2b93eba10dea6fe56c8a",
          "message": "Merge pull request #749 from LoveDaisy/goal/remove-the-unused-tl-expected-dependency\n\nRemove the unused tl-expected dependency",
          "timestamp": "2026-12-09T00:14:13+08:00",
          "tree_id": "ece8e22150cd8b3b0f9af010c1eceefcdbc04905",
          "url": "https://github.com/LoveDaisy/Lumice/commit/a1032e9d25c9afd96aab2b93eba10dea6fe56c8a"
        },
        "date": 1796747033187,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 101.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.1,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 95.1,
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
          "id": "222ba8591dd089359cf6aa6a29039fb3c28ee912",
          "message": "Merge pull request #752 from LoveDaisy/goal/add-divergent-light-core-math-header-and-bandsum\n\nAdd divergent light core math header and BandSum oracle",
          "timestamp": "2026-12-09T00:41:58+08:00",
          "tree_id": "5cc205c1db8fe80798b61ab0a3b9f6eea087c865",
          "url": "https://github.com/LoveDaisy/Lumice/commit/222ba8591dd089359cf6aa6a29039fb3c28ee912"
        },
        "date": 1796748625591,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 93.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100,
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
          "id": "5627e1ced497301bab75658f1854a8845a8b3f1e",
          "message": "Merge pull request #753 from LoveDaisy/goal/retire-staged-mode-unify-renderappframe-and-add\n\nRetire Staged mode, unify RenderAppFrame, and add gui_unit_test to quick",
          "timestamp": "2026-12-09T03:31:04+08:00",
          "tree_id": "d3517aa21a4a4dc700618e378b393e0556ba3111",
          "url": "https://github.com/LoveDaisy/Lumice/commit/5627e1ced497301bab75658f1854a8845a8b3f1e"
        },
        "date": 1796759260452,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 85.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.6,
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
          "id": "f455cd741398cd3f71e9b208d6a2fc289ff791cc",
          "message": "Merge pull request #754 from LoveDaisy/goal/add-lamp-schema-lightgeometry-c-api-v500-and-cpu\n\nAdd lamp schema, LightGeometry C API v500, and CPU divergent simulation",
          "timestamp": "2026-12-09T04:08:18+08:00",
          "tree_id": "0aa4dbb6fb6d5bc2d2beccb17da7f7914e8fc06e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f455cd741398cd3f71e9b208d6a2fc289ff791cc"
        },
        "date": 1796761503825,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 89.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.8,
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
          "id": "d2adcb7d79480ed70cf41734dc666ae71f0b345d",
          "message": "Merge pull request #755 from LoveDaisy/goal/add-render-component-kit-shared-gui-test-harness\n\nAdd Render component kit, shared GUI test harness, and bare-ImGui ratchet",
          "timestamp": "2026-12-09T04:38:08+08:00",
          "tree_id": "e4058849240b8fa045af2a642f1f9b9dfefae461",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d2adcb7d79480ed70cf41734dc666ae71f0b345d"
        },
        "date": 1796762842589,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 90.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.9,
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
          "id": "e1e1a2b13e7f8d7c6f9cc6fd4f8132764c065396",
          "message": "Merge pull request #756 from LoveDaisy/goal/add-stable-entryid-stableidpool-entryeditorprese\n\nAdd stable EntryId/StableIdPool, EntryEditorPresenter, ActiveEntry Duplicate, and slim entry tests",
          "timestamp": "2026-12-09T09:13:55+08:00",
          "tree_id": "6070fd129821163c518d9432ad550913aae5b263",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e1e1a2b13e7f8d7c6f9cc6fd4f8132764c065396"
        },
        "date": 1796779891416,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 94.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.9,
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
          "id": "0427ad4058d4a56f3978467c68ffdab7d5df08dd",
          "message": "Merge pull request #757 from LoveDaisy/goal/split-oversized-path-inspector-test-to-fit-60s-w\n\nSplit oversized path_inspector test to fit 60s watchdog",
          "timestamp": "2026-12-09T09:58:41+08:00",
          "tree_id": "69e4b8f8d2d553afba12dcab5824f7e6232c2555",
          "url": "https://github.com/LoveDaisy/Lumice/commit/0427ad4058d4a56f3978467c68ffdab7d5df08dd"
        },
        "date": 1796782055178,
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
            "value": 98.4,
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
          "id": "4203943b4d18efa398d82d2aef0ca415e0b48865",
          "message": "Merge pull request #759 from LoveDaisy/goal/temporarily-raise-macos-e2e-slow-performance-bud\n\nTemporarily raise macOS e2e-slow-performance budget for slow runners",
          "timestamp": "2026-12-09T12:11:48+08:00",
          "tree_id": "b0e65d13af2f0fac381a6fe4c771a5d4a603de56",
          "url": "https://github.com/LoveDaisy/Lumice/commit/4203943b4d18efa398d82d2aef0ca415e0b48865"
        },
        "date": 1796789973247,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 107.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.5,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.2,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.6,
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
          "id": "6debf4b4eafaa4ae75834587623a7ec0e23a058d",
          "message": "Merge pull request #758 from LoveDaisy/goal/add-metal-and-cuda-divergent-light-backends-with\n\nAdd Metal and CUDA divergent light backends with parity and E2E tests",
          "timestamp": "2026-12-09T12:29:29+08:00",
          "tree_id": "238697b2bdd8a6e862371a6a4146238fac51bb6f",
          "url": "https://github.com/LoveDaisy/Lumice/commit/6debf4b4eafaa4ae75834587623a7ec0e23a058d"
        },
        "date": 1796791329513,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 89.5,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.2,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.5,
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
          "id": "9cf4d6406c6cc96a2d11bda8fcbbeabf186b19db",
          "message": "Merge pull request #760 from LoveDaisy/goal/migrate-edit-modals-and-crystal-cards-to-compone\n\nMigrate edit_modals and crystal cards to components, slim edit/filter GUI tests",
          "timestamp": "2026-12-09T14:02:40+08:00",
          "tree_id": "ff70f3f93739790e527df416d7f36cdac2d810e1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9cf4d6406c6cc96a2d11bda8fcbbeabf186b19db"
        },
        "date": 1796797001693,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 83,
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
          "id": "9e53cc1a889d11f87ac593acf51fdcdbce501aa2",
          "message": "Merge pull request #762 from LoveDaisy/goal/polish-crystal-cards-edit-entry-analyze-list-and\n\nPolish crystal cards, Edit Entry, Analyze list, and Link cues",
          "timestamp": "2026-12-09T18:52:34+08:00",
          "tree_id": "2453c772df752340f091216937c7e4adde40ad15",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9e53cc1a889d11f87ac593acf51fdcdbce501aa2"
        },
        "date": 1796814193162,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 96.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.1,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 96.1,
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
          "id": "29b1b8469240207ff2e8dc506cef2ec76a7b03b9",
          "message": "Merge pull request #761 from LoveDaisy/goal/soften-ci-duration-gate-slim-slow-tests-harden-l\n\nSoften CI duration gate, slim slow tests, harden Linux apt",
          "timestamp": "2026-12-09T19:07:23+08:00",
          "tree_id": "f90d5a06a4f411a827d56308cec8cdfc7b87e1ea",
          "url": "https://github.com/LoveDaisy/Lumice/commit/29b1b8469240207ff2e8dc506cef2ec76a7b03b9"
        },
        "date": 1796815030169,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 89.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.9,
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
          "id": "e3a4cff246876b30b8d45baed881894a4c3f3bba",
          "message": "Merge pull request #763 from LoveDaisy/goal/split-file-io-into-headless-presenter-codecs-and\n\nSplit file_io into headless presenter codecs and slim file GUI tests",
          "timestamp": "2026-12-09T19:39:11+08:00",
          "tree_id": "52054819f08eee62e5737d8a249025cb2732372d",
          "url": "https://github.com/LoveDaisy/Lumice/commit/e3a4cff246876b30b8d45baed881894a4c3f3bba"
        },
        "date": 1796816532060,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 84.8,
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
          "id": "36929305fa380fb0a7078329937bbe2c5bcad93a",
          "message": "Merge pull request #764 from LoveDaisy/goal/extract-colorclasspresenter-migrate-colors-to-dr\n\nExtract ColorClassPresenter, migrate Colors to DrawCardList, slim tests",
          "timestamp": "2026-12-09T21:12:30+08:00",
          "tree_id": "5c8fd989764425bf6e4d015819a87c98cb19c4f9",
          "url": "https://github.com/LoveDaisy/Lumice/commit/36929305fa380fb0a7078329937bbe2c5bcad93a"
        },
        "date": 1796822140484,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 90.3,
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
            "value": 96.1,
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
          "id": "842b71b8f1ad20fe394c25a85daeff09e1c416fd",
          "message": "Merge pull request #765 from LoveDaisy/goal/migrate-fieldschema-defaults-summary-and-redesig\n\nMigrate FieldSchema/Defaults/Summary and redesign Spectrum non-modal",
          "timestamp": "2026-12-10T00:28:09+08:00",
          "tree_id": "9ad4dd0b9554ee7fd69e4d73b826c812943a1cc1",
          "url": "https://github.com/LoveDaisy/Lumice/commit/842b71b8f1ad20fe394c25a85daeff09e1c416fd"
        },
        "date": 1796833883088,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 89.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.9,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.9,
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
          "id": "d2b6347f0475d5d6e5c80889f345d66c23078d36",
          "message": "Merge pull request #766 from LoveDaisy/goal/extract-rendersessionpresenter-and-fakeengineses\n\nExtract RenderSessionPresenter and FakeEngineSession, slim lifecycle tests",
          "timestamp": "2026-12-10T01:56:47+08:00",
          "tree_id": "ee422c94a9fb8e49aad3447810ab4b3bf028ac4b",
          "url": "https://github.com/LoveDaisy/Lumice/commit/d2b6347f0475d5d6e5c80889f345d66c23078d36"
        },
        "date": 1796839184199,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 97.3,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 99.8,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.7,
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
          "id": "f493f32953e83c1c0ef0b5fec4cd5126ba644a1d",
          "message": "Merge pull request #767 from LoveDaisy/goal/unify-armedmode-and-escape-router-promote-render\n\nUnify ArmedMode and Escape router, promote Render views to strict",
          "timestamp": "2026-12-10T03:43:30+08:00",
          "tree_id": "e9b0a9179778557f91fdcbd2e0ddf10eab75f7e2",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f493f32953e83c1c0ef0b5fec4cd5126ba644a1d"
        },
        "date": 1796845617473,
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
            "value": 99.2,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 94.6,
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
          "id": "f0a9eb80947383ec476f90a3dde0a98099fcb073",
          "message": "Merge pull request #768 from LoveDaisy/goal/style-native-main-window-titlebar-dark-on-macos\n\nStyle native main-window titlebar dark on macOS and Windows",
          "timestamp": "2026-12-10T09:29:46+08:00",
          "tree_id": "01d6f15f121a2b2dd82bdb2a48bae2f3f95dc317",
          "url": "https://github.com/LoveDaisy/Lumice/commit/f0a9eb80947383ec476f90a3dde0a98099fcb073"
        },
        "date": 1796866411854,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 82.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 97.9,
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
          "id": "3d4ff7bbc27144f27e4a15e2e7106f84964de3c8",
          "message": "Merge pull request #769 from LoveDaisy/goal/polish-cardlist-drag-dimming-and-floating-titleb\n\nPolish CardList drag/dimming and floating titlebars",
          "timestamp": "2026-12-10T10:12:55+08:00",
          "tree_id": "a47ad8c5c43b04d5e18f4c09e03093014923895e",
          "url": "https://github.com/LoveDaisy/Lumice/commit/3d4ff7bbc27144f27e4a15e2e7106f84964de3c8"
        },
        "date": 1796869130398,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 94,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 99.7,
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
          "id": "7d0fe5cebfd0a318ea04b3325f877567033d189c",
          "message": "Merge pull request #770 from LoveDaisy/goal/use-n-ids-in-analyze-list-and-gate-run-analyze-o\n\nUse #N IDs in Analyze list and gate Run Analyze on clean Run",
          "timestamp": "2026-12-10T11:17:44+08:00",
          "tree_id": "2cb5ec8e42b8fcfd23ef8f3a5279408e62cba47a",
          "url": "https://github.com/LoveDaisy/Lumice/commit/7d0fe5cebfd0a318ea04b3325f877567033d189c"
        },
        "date": 1796872854917,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 87.6,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.8,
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
          "id": "9ec2d64a2b5258ac5ad8a352e489f5983c587873",
          "message": "Merge pull request #771 from LoveDaisy/goal/fix-random-skeleton-classification-and-guard-lar\n\nFix Random skeleton classification and guard large-angle blur envelopes",
          "timestamp": "2026-12-10T22:56:31+08:00",
          "tree_id": "7379306c06e2f373ec9cadc657dfde614c94eec3",
          "url": "https://github.com/LoveDaisy/Lumice/commit/9ec2d64a2b5258ac5ad8a352e489f5983c587873"
        },
        "date": 1796914776056,
        "tool": "customBiggerIsBetter",
        "benches": [
          {
            "name": "macOS ARM64",
            "value": 92.4,
            "unit": "%"
          },
          {
            "name": "Ubuntu ARM64",
            "value": 100.1,
            "unit": "%"
          },
          {
            "name": "Ubuntu x86_64",
            "value": 98.3,
            "unit": "%"
          },
          {
            "name": "Windows MSVC x86_64",
            "value": 95.5,
            "unit": "%"
          }
        ]
      }
    ]
  }
}