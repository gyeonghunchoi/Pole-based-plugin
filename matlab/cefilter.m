function [y, info] = cefilter(x, fs, model, fn, zeta, driveDb)
%CEFILTER  The nine CEFilter models in plain MATLAB. No toolbox needed (also runs in GNU Octave).
%
%   y = cefilter(x, fs, model, fn, zeta)          filters the columns of x
%   y = cefilter(x, fs, model, fn, zeta, driveDb) also adds harmonics
%   [y, info] = cefilter(...)                     info.poles (rad/s), info.K, info.wn, info.wc
%
%   model : 'lp', 'hp', 'bp', 'notch', 'k35', 'k35hp', 'moog', 'diode' or 'comb'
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
    names = {'lp', 'hp', 'bp', 'notch', 'comb', 'k35', 'k35hp', 'moog', 'diode'};
    if ~any(strcmp(model, names))
        error('cefilter:model', 'model must be one of: %s', strjoin(names, ', '));
    end
    linear = any(strcmp(model, names(1:5)));

    if isrow(x), x = x.'; end
    fn = min(max(fn, 20), 0.49*fs);

    % Keep the linear filters stable. K35 and the ladders may go slightly past the imaginary axis (self-oscillation).
    if strcmp(model, 'comb'), zeta = min(max(zeta, 0.02), 0.3); end
    if linear, zeta = min(max(zeta, 0.02), 2); else, zeta = min(max(zeta, -0.1), 1); end

    wn = 2*pi*fn;  wc = wn;  K = 0;
    switch model
        case {'k35', 'k35hp'}
            K = 2 - 2*zeta;                        % s^2 + (2-K)*wn*s + wn^2
        case 'moog'
            c = sqrt(1 - zeta^2);
            r = c/(c + zeta);                      % r = K^(1/4)/sqrt(2)
            K = 4*r^4;                             % (1 + s/wc)^4 + K = 0
            wc = wn/sqrt((1-r)^2 + r^2);
        case 'diode'                               % x^4 + a(1)x^3 + a(2)x^2 + a(3)x + 1 + K = 0, x = s/wc
            a = [2^2.75, 10*sqrt(2), 2^3.25];
            c = -zeta;                             % imaginary part must vanish: a cubic in rho = |x|
            rho = roots([8*c^3-4*c, a(1)*(4*c^2-1), a(2)*2*c, a(3)]);
            rho = min(real(rho(abs(imag(rho)) < 1e-6 & real(rho) > 0)));
            x1 = rho*(c + 1j*sqrt(1 - zeta^2));
            K = max(0, -real(polyval([1, a, 1], x1)));
            wc = wn/rho;
        case 'comb'                                % poles at (log(K) + j*2*pi*n)/T, T = 2*pi/wc
            wc = wn*sqrt(1 - zeta^2);
            K = exp(-2*pi*zeta*wn/wc);
    end

    if strcmp(model, 'moog')
        p = wc*(-1 + K^0.25*exp(1j*pi/4*[1; -1; 3; -3]));
    elseif strcmp(model, 'diode')
        p = wc*roots([1, a, 1 + K]);
    elseif strcmp(model, 'comb')
        p = -zeta*wn + 1j*wc*(-9:9).';             % the first few of infinitely many
    else
        p = roots([1, 2*zeta*wn, wn^2]);
    end
    info = struct('poles', p, 'zeta', zeta, 'wn', wn, 'wc', wc, 'K', K);

    g = tan(pi*fn/fs)*wc/wn;                       % trapezoidal integrator, exact at fn
    gain = 10^(driveDb/20);
    y = zeros(size(x));

    for ch = 1:size(x, 2)
        s = zeros(4, 1);  v = zeros(4, 1);
        D = 2*pi*fs/wc;  whole = floor(D);  f = D - whole;    % comb delay in samples
        line = zeros(whole + 3, 1);
        for n = 1:size(x, 1)
            in = x(n, ch);
            switch model
                case {'lp', 'hp', 'bp', 'notch'}
                    if gain > 1, in = gain^0.7*tanh((gain-1)*in)/(gain-1); end
                    hp = (in - (2*zeta+g)*s(1) - s(2))/(1 + g*(2*zeta+g));
                    bp = g*hp + s(1);
                    lp = g*bp + s(2);
                    s(1) = bp + g*hp;
                    s(2) = lp + g*bp;
                    switch model
                        case 'lp',    y(n, ch) = lp;
                        case 'hp',    y(n, ch) = hp;
                        case 'bp',    y(n, ch) = 2*zeta*bp;
                        case 'notch', y(n, ch) = hp + lp;
                    end

                case 'comb'                        % y(t) = x(t) + K*y(t - T), cubic between samples
                    if gain > 1, in = gain^0.7*tanh((gain-1)*in)/(gain-1); end
                    h = [-f*(f-1)*(f-2)/6, (f+1)*(f-1)*(f-2)/2, -(f+1)*f*(f-2)/2, (f+1)*f*(f-1)/6];
                    y(n, ch) = in + K*(h*line(whole-1:whole+2));
                    line = [y(n, ch); line(1:end-1)];

                case {'k35', 'k35hp'}              % solve w = in + K*(y1 - y2), stage input tanh(w)
                    G = g/(1+g);
                    a = K*G*(1-G);
                    highpass = strcmp(model, 'k35hp');
                    if highpass, back = s(2) - G*s(1); else, back = (1-G)*s(1) - s(2); end
                    known = gain*in + K*back/(1+g);
                    w = v(1);
                    for i = 1:12
                        t = tanh(w);
                        d = (w - known - a*t)/(1 - a*(1-t^2));
                        w = w - d;
                        if abs(d) < 1e-9, break; end
                    end
                    v(1) = w;
                    d1 = (tanh(w) - s(1))*G;  y1 = d1 + s(1);  s(1) = y1 + d1;
                    if highpass, y1 = tanh(w) - y1; end
                    d2 = (y1 - s(2))*G;       y2 = d2 + s(2);  s(2) = y2 + d2;
                    if highpass, y2 = y1 - y2; end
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

                case 'diode'                       % neighbours load each other, first capacitor half as large
                    q = g*2^-0.25*[2; 1; 1; 1];
                    for i = 1:16
                        t0 = tanh(gain*in - K*v(4));
                        t = tanh(v - [v(2:4); 0]);
                        u = 1 - t.^2;
                        F = v - s - q.*([t0; t(1:3)] - t);
                        J = eye(4) + diag(q.*(u + [0; u(1:3)])) - diag(q(1:3).*u(1:3), 1) - diag(q(2:4).*u(1:3), -1);
                        J(1, 4) = J(1, 4) + q(1)*K*(1-t0^2);
                        d = J\F;
                        v = v - d;
                        if max(abs(d)) < 1e-9, break; end
                    end
                    s = 2*v - s;
                    y(n, ch) = gain^-0.7*(1 + K/2)*v(4);
            end
        end
    end
end
