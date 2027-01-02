<!--
Copyright 2027 The Munkin Authors
You can use, redistribute, and/or modify this source code under
the terms of the GPL-3.0 license that can be found in the LICENSE file.

The donut of the logo, that loses a bite with each step of the welcome.
-->
<script lang="ts">
    // `bites` is how many it has lost. It shows a bit more when `whole`.
    const { bites, whole }: { bites: number; whole: boolean } = $props();

    const CENTER = 260;
    // Where each one goes, in degrees. The first one is the one of the logo.
    const ANGLES = [262, 150, 205, 312, 105, 22];

    const around = (x: number, y: number, radius: number, angle: number) => ({
        x: x + radius * Math.cos(angle),
        y: y + radius * Math.sin(angle),
    });

    // Each one is a mouth and the marks of the teeth around it.
    const mouths = ANGLES.map((degrees) => {
        const angle = (degrees * Math.PI) / 180;
        const mouth = around(CENTER, CENTER, 224, angle);
        const teeth = [-2, -1, 0, 1, 2].map((tooth) => ({
            ...around(mouth.x, mouth.y, 70, angle + Math.PI + tooth * 0.62),
            radius: 31,
        }));
        return [{ ...mouth, radius: 84 }, ...teeth];
    });

    // The edge of the glaze isn't a perfect circle.
    const glaze = Array.from({ length: 361 }, (_, degrees) => {
        const angle = (degrees * Math.PI) / 180;
        const radius =
            196 + 9 * Math.sin(9 * angle) + 4.5 * Math.sin(5 * angle + 1);
        const { x, y } = around(CENTER, CENTER, radius, angle);
        return `${degrees ? "L" : "M"}${x.toFixed(1)} ${y.toFixed(1)}`;
    }).join("");
</script>

<svg
    class:whole
    style:--turn={`${-7 * bites}deg`}
    viewBox="0 0 520 520"
    aria-hidden="true"
>
    <defs>
        <mask id="bites">
            <rect width="520" height="520" fill="#fff" />
            <circle cx={CENTER} cy={CENTER} r="66" />
            {#each mouths as mouth, index}
                {#each mouth as { x, y, radius }}
                    <circle
                        class="bite"
                        cx={x}
                        cy={y}
                        style:r={`${index < bites ? radius : 0}px`}
                    />
                {/each}
            {/each}
        </mask>
    </defs>
    <g mask="url(#bites)">
        <circle cx={CENTER} cy={CENTER} r="222" fill="#c7753a" />
        <path d={`${glaze}Z`} fill="#f6d984" />
        <circle cx={CENTER} cy={CENTER} r="82" fill="#c7753a" />
        <path
            d="M112 232A152 152 0 0 1 196 122"
            fill="none"
            stroke="#fff5d6"
            stroke-width="20"
            stroke-linecap="round"
        />
    </g>
</svg>

<style>
    svg {
        position: fixed;
        top: 50%;
        right: calc(var(--donut-size) * -0.36);
        z-index: 0;
        width: var(--donut-size);
        height: var(--donut-size);
        transform: translateY(-50%) rotate(var(--turn));
        transition: transform 0.7s cubic-bezier(0.2, 0.9, 0.3, 1);
        animation: roll-in 1s cubic-bezier(0.2, 0.9, 0.3, 1);

        &.whole {
            transform: translate(-14%, -50%) rotate(var(--turn));
        }
    }

    .bite {
        transition: r 0.4s cubic-bezier(0.2, 1.2, 0.4, 1);
    }

    @keyframes roll-in {
        from {
            transform: translate(80%, -50%) rotate(120deg);
        }
    }

    @media (prefers-reduced-motion: reduce) {
        svg {
            animation: none;
        }

        svg,
        .bite {
            transition: none;
        }
    }
</style>
