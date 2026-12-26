function [y, info] = cefilter(x, fs, model, fn, zeta, driveDb)
%CEFILTER  The four CEFilter models in plain MATLAB. No toolbox needed (also runs in GNU Octave).
%
%   y = cefilter(x, fs, model, fn, zeta)          filters the columns of x
%   y = cefilter(x, fs, model, fn, zeta, driveDb) also adds harmonics
%   [y, info] = cefilter(...)                     info.poles (rad/s), info.K, info.wn, info.wc
%
%   model : 'lp', 'hp', 'k35' or 'moog'
%   fn    : natural frequency in Hz (wn = 2*pi*fn)
%   zeta  : damping ratio of the dominant pole pair. Small rings longer, Q = 1/(2*zeta)
%
%   Example
%     fs = 44100;  t = (0:fs-1)'/fs;
%     saw = 2*mod(110*t, 1) - 1;
%     [y, info] = cefilter(0.3*saw, fs, 'moog', 800, 0.12);
%     soundsc(y, fs);
%     plot(real(info.poles), imag(info.poles), 'x'); grid on

    if nargin < 6, driveDb = 0; end
    model = lower(model);
    linear = any(strcmp(model, {'lp', 'hp'}));
    if ~linear && ~any(strcmp(model, {'k35', 'moog'}))
        error('cefilter:model', 'model must be lp, hp, k35 or moog');
    end

    if isrow(x), x = x.'; end
    fn = min(max(fn, 20), 0.49*fs);

    % Keep the linear filters stable. K35 and Moog may go slightly past the imaginary axis (self-oscillation).
    if linear, zeta = min(max(zeta, 0.02), 2); else, zeta = min(max(zeta, -0.1), 1); end

    wn = 2*pi*fn;  wc = wn;  K = 0;
    switch model
        case 'k35'
            K = 2 - 2*zeta;                        % s^2 + (2-K)*wn*s + wn^2
        case 'moog'
            c = sqrt(1 - zeta^2);
            r = c/(c + zeta);                      % r = K^(1/4)/sqrt(2)
            K = 4*r^4;                             % (1 + s/wc)^4 + K = 0
            wc = wn/sqrt((1-r)^2 + r^2);
    end

    if strcmp(model, 'moog')
        p = wc*(-1 + K^0.25*exp(1j*pi/4*[1; -1; 3; -3]));
    else
        p = roots([1, 2*zeta*wn, wn^2]);
    end
    info = struct('poles', p, 'zeta', zeta, 'wn', wn, 'wc', wc, 'K', K);

    g = tan(pi*fn/fs)*wc/wn;                       % trapezoidal integrator, exact at fn
    gain = 10^(driveDb/20);
    y = zeros(size(x));

    for ch = 1:size(x, 2)
        s = zeros(4, 1);  v = zeros(4, 1);
        for n = 1:size(x, 1)
            in = x(n, ch);
            switch model
                case {'lp', 'hp'}
                    if gain > 1, in = gain^0.7*tanh((gain-1)*in)/(gain-1); end
                    hp = (in - (2*zeta+g)*s(1) - s(2))/(1 + g*(2*zeta+g));
                    bp = g*hp + s(1);
                    lp = g*bp + s(2);
                    s(1) = bp + g*hp;
                    s(2) = lp + g*bp;
                    if strcmp(model, 'hp'), y(n, ch) = hp; else, y(n, ch) = lp; end

                case 'k35'                         % solve w = in + K*(y1 - y2), stage input tanh(w)
                    G = g/(1+g);
                    a = K*G*(1-G);
                    known = gain*in + K*((1-G)*s(1) - s(2))/(1+g);
                    w = v(1);
                    for i = 1:12
                        t = tanh(w);
                        d = (w - known - a*t)/(1 - a*(1-t^2));
                        w = w - d;
                        if abs(d) < 1e-9, break; end
                    end
                    v(1) = w;
                    d1 = (tanh(w) - s(1))*G;  y1 = d1 + s(1);  s(1) = y1 + d1;
                    d2 = (y1 - s(2))*G;       y2 = d2 + s(2);  s(2) = y2 + d2;
                    y(n, ch) = gain^-0.7*y2;

                case 'moog'                        % dv(i)/dt = wc*(tanh(v(i-1)) - tanh(v(i)))
                    for i = 1:12
                        t0 = tanh(gain*in - K*v(4));
                        t = tanh(v);
                        F = v - s - g*([t0; t(1:3)] - t);
                        J = eye(4) + g*diag(1-t.^2) - g*diag(1-t(1:3).^2, -1);
                        J(1, 4) = J(1, 4) + g*K*(1-t0^2);
                        d = J\F;
                        v = v - d;
                        if max(abs(d)) < 1e-9, break; end
                    end
                    s = 2*v - s;
                    y(n, ch) = gain^-0.7*v(4);
            end
        end
    end
end
